// SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
// SPDX-License-Identifier: Apache-2.0

#include "flow_writer.hpp"
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <algorithm>
#include <functional>
#include <iostream>
#include <memory>
#include <sstream>
#include <utility>
#include <vector>
#include <mxl/flow.h>
#include <mxl/time.h>
#include "common/pattern.hpp"
#include "common/shutdown.hpp"

namespace mxl_nmos_example
{
    namespace
    {
        // Releases a flow writer. mxlReleaseFlowWriter also needs the instance, so the deleter holds it.
        struct FlowWriterDeleter
        {
            mxlInstance instance;

            void operator()(mxlFlowWriter writer) const
            {
                mxlReleaseFlowWriter(instance, writer);
            }
        };

        void copy_floats_to_channel(mxlMutableWrappedMultiBufferSlice const& slices, std::size_t channel, float const* samples,
            std::size_t sample_count)
        {
            auto written = std::size_t{0};
            for (auto fragment = 0; (fragment < 2) && (written < sample_count); ++fragment)
            {
                auto const& part = slices.base.fragments[fragment];
                if ((part.pointer == nullptr) || (part.size == 0))
                {
                    continue;
                }
                auto* destination = static_cast<std::uint8_t*>(part.pointer) + (channel * slices.stride);
                auto const floats = part.size / sizeof(float);
                auto const n = std::min(floats, sample_count - written);
                std::memcpy(destination, samples + written, n * sizeof(float));
                written += n;
            }
        }

        // Get the index to write next. A writer that is behind catches up, unless that needs a burst of more than max_burst grains or
        // samples. Then it skips to the current index. MXL marks the skipped grains invalid and sets the skipped samples to 0.
        std::uint64_t limit_burst(std::uint64_t index, std::uint64_t batch, std::uint64_t max_burst, mxlRational const& rate)
        {
            auto const current = mxlGetCurrentIndex(&rate);
            if ((current > index) && ((current - index + batch) > max_burst))
            {
                auto message = std::ostringstream{};
                message << "writer is " << (current - index) << " indices behind, skipping to the current index\n";
                std::cerr << message.str();
                return current;
            }
            return index;
        }

        void video_loop(mxlInstance instance, std::string const& flow_def, std::atomic<bool> const& stop)
        {
            mxlFlowWriter handle = nullptr;
            auto config = mxlFlowConfigInfo{};
            auto created = false;
            if (mxlCreateFlowWriter(instance, flow_def.c_str(), "{}", &handle, &config, &created) != MXL_STATUS_OK)
            {
                std::cerr << "failed to create video flow writer\n";
                request_shutdown(EXIT_FAILURE);
                return;
            }
            auto const writer = std::unique_ptr<mxlFlowWriter_t, FlowWriterDeleter>{handle, FlowWriterDeleter{instance}};
            // Start at the index for the current time, then keep a count of our own, so that a late wake-up does not skip a grain.
            auto const rate = config.common.grainRate;
            // The MXL timing model advises writers not to write more than half of the ring buffer in a burst.
            auto const max_burst = std::uint64_t{config.discrete.grainCount / 2};
            auto index = mxlGetCurrentIndex(&rate);
            while (!stop.load())
            {
                auto grain = mxlGrainInfo{};
                std::uint8_t* buffer = nullptr;
                auto status = mxlFlowWriterOpenGrain(writer.get(), index, &grain, &buffer);
                if (status != MXL_STATUS_OK)
                {
                    auto message = std::ostringstream{};
                    message << "failed to open video grain: status " << status << '\n';
                    std::cerr << message.str();
                    request_shutdown(EXIT_FAILURE);
                    return;
                }
                fill_v210_colour_bars(
                    buffer, grain.grainSize, kVideoWidth, kVideoHeight, static_cast<int>(index % static_cast<std::uint64_t>(kVideoWidth)));
                grain.validSlices = grain.totalSlices;
                status = mxlFlowWriterCommitGrain(writer.get(), &grain);
                if (status != MXL_STATUS_OK)
                {
                    mxlFlowWriterCancelGrain(writer.get());
                    auto message = std::ostringstream{};
                    message << "failed to commit video grain: status " << status << '\n';
                    std::cerr << message.str();
                    request_shutdown(EXIT_FAILURE);
                    return;
                }
                // Sleep until the next grain is due. mxlGetNsUntilIndex returns 0 when the writer is behind, so it catches up.
                ++index;
                mxlSleepForNs(mxlGetNsUntilIndex(index, &rate));
                index = limit_burst(index, 1, max_burst, rate);
            }
        }

        void audio_loop(mxlInstance instance, std::string const& flow_def, std::atomic<bool> const& stop)
        {
            mxlFlowWriter handle = nullptr;
            auto config = mxlFlowConfigInfo{};
            auto created = false;
            if (mxlCreateFlowWriter(instance, flow_def.c_str(), "{}", &handle, &config, &created) != MXL_STATUS_OK)
            {
                std::cerr << "failed to create audio flow writer\n";
                request_shutdown(EXIT_FAILURE);
                return;
            }
            auto const writer = std::unique_ptr<mxlFlowWriter_t, FlowWriterDeleter>{handle, FlowWriterDeleter{instance}};
            auto const rate = config.common.grainRate;
            // Commit the batch size that the flow configuration suggests.
            auto const batch = std::size_t{config.common.maxCommitBatchSizeHint};
            auto const max_burst = std::uint64_t{config.continuous.bufferLength / 2};
            auto samples = std::vector<float>(batch);
            // For continuous flows, the index passed to MXL is the last sample of the batch.
            auto index = mxlGetCurrentIndex(&rate);
            while (!stop.load())
            {
                auto slices = mxlMutableWrappedMultiBufferSlice{};
                auto status = mxlFlowWriterOpenSamples(writer.get(), index, batch, &slices);
                if (status != MXL_STATUS_OK)
                {
                    auto message = std::ostringstream{};
                    message << "failed to open audio samples: status " << status << '\n';
                    std::cerr << message.str();
                    request_shutdown(EXIT_FAILURE);
                    return;
                }
                fill_float32_tone(samples.data(), batch, kAudioSampleRate, kToneHertz, index - batch + 1);
                for (auto ch = std::size_t{0}; ch < slices.count; ++ch)
                {
                    copy_floats_to_channel(slices, ch, samples.data(), batch);
                }
                status = mxlFlowWriterCommitSamples(writer.get());
                if (status != MXL_STATUS_OK)
                {
                    mxlFlowWriterCancelSamples(writer.get());
                    auto message = std::ostringstream{};
                    message << "failed to commit audio samples: status " << status << '\n';
                    std::cerr << message.str();
                    request_shutdown(EXIT_FAILURE);
                    return;
                }
                index += batch;
                mxlSleepForNs(mxlGetNsUntilIndex(index, &rate));
                index = limit_burst(index, batch, max_burst, rate);
            }
        }
    }

    FlowWriterThread::FlowWriterThread(mxlInstance instance, std::string flow_def, bool video)
        : instance_{instance}
        , flow_def_{std::move(flow_def)}
        , video_{video}
    {}

    FlowWriterThread::~FlowWriterThread()
    {
        stop();
    }

    void FlowWriterThread::start()
    {
        auto const lock = std::scoped_lock{mutex_};
        if (thread_.joinable())
        {
            return;
        }
        stop_.store(false);
        thread_ = std::thread(video_ ? video_loop : audio_loop, instance_, std::cref(flow_def_), std::cref(stop_));
    }

    void FlowWriterThread::stop()
    {
        auto const lock = std::scoped_lock{mutex_};
        stop_.store(true);
        if (thread_.joinable())
        {
            thread_.join();
        }
    }
}
