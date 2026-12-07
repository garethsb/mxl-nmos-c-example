// SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
// SPDX-License-Identifier: Apache-2.0

#include "flow_writer.hpp"
#include <cstdint>
#include <cstring>
#include <algorithm>
#include <functional>
#include <iostream>
#include <utility>
#include <vector>
#include <mxl/flow.h>
#include <mxl/time.h>
#include "common/pattern.hpp"

namespace mxl_nmos_example
{
    namespace
    {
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

        void video_loop(mxlInstance instance, std::string const& flow_def, std::atomic<bool> const& stop)
        {
            mxlFlowWriter writer = nullptr;
            auto config = mxlFlowConfigInfo{};
            auto created = false;
            if (mxlCreateFlowWriter(instance, flow_def.c_str(), "{}", &writer, &config, &created) != MXL_STATUS_OK)
            {
                std::cerr << "failed to create video flow writer\n";
                return;
            }
            auto const rate = config.common.grainRate;
            while (!stop.load())
            {
                auto const index = mxlGetCurrentIndex(&rate);
                if (index == MXL_UNDEFINED_INDEX)
                {
                    mxlSleepForNs(1'000'000);
                    continue;
                }
                auto grain = mxlGrainInfo{};
                std::uint8_t* buffer = nullptr;
                auto const status = mxlFlowWriterOpenGrain(writer, index, &grain, &buffer);
                if (status != MXL_STATUS_OK)
                {
                    mxlSleepForNs(1'000'000);
                    continue;
                }
                fill_v210_colour_bars(
                    buffer, grain.grainSize, kVideoWidth, kVideoHeight, static_cast<int>(index % static_cast<std::uint64_t>(kVideoWidth)));
                grain.validSlices = grain.totalSlices;
                if (mxlFlowWriterCommitGrain(writer, &grain) != MXL_STATUS_OK)
                {
                    mxlFlowWriterCancelGrain(writer);
                }
                auto const wait_ns = mxlGetNsUntilIndex(index + 1, &rate);
                if ((wait_ns != MXL_UNDEFINED_INDEX) && (wait_ns > 0))
                {
                    mxlSleepForNs(wait_ns);
                }
            }
            mxlReleaseFlowWriter(instance, writer);
        }

        void audio_loop(mxlInstance instance, std::string const& flow_def, std::atomic<bool> const& stop)
        {
            mxlFlowWriter writer = nullptr;
            auto config = mxlFlowConfigInfo{};
            auto created = false;
            if (mxlCreateFlowWriter(instance, flow_def.c_str(), "{}", &writer, &config, &created) != MXL_STATUS_OK)
            {
                std::cerr << "failed to create audio flow writer\n";
                return;
            }
            auto const rate = config.common.grainRate;
            auto const batch = static_cast<std::size_t>(kAudioBatchSamples);
            auto samples = std::vector<float>(batch);
            while (!stop.load())
            {
                auto const index = mxlGetCurrentIndex(&rate);
                if (index == MXL_UNDEFINED_INDEX)
                {
                    mxlSleepForNs(1'000'000);
                    continue;
                }
                // Index is the end of the batch.
                if (index < batch)
                {
                    mxlSleepForNs(1'000'000);
                    continue;
                }
                auto slices = mxlMutableWrappedMultiBufferSlice{};
                if (mxlFlowWriterOpenSamples(writer, index, batch, &slices) != MXL_STATUS_OK)
                {
                    mxlSleepForNs(1'000'000);
                    continue;
                }
                auto const first = index - batch + 1;
                fill_float32_tone(samples.data(), batch, kAudioSampleRate, kToneHertz, first);
                for (auto ch = std::size_t{0}; ch < slices.count; ++ch)
                {
                    copy_floats_to_channel(slices, ch, samples.data(), batch);
                }
                if (mxlFlowWriterCommitSamples(writer) != MXL_STATUS_OK)
                {
                    mxlFlowWriterCancelSamples(writer);
                }
                auto const wait_ns = mxlGetNsUntilIndex(index + batch, &rate);
                if ((wait_ns != MXL_UNDEFINED_INDEX) && (wait_ns > 0))
                {
                    mxlSleepForNs(wait_ns);
                }
            }
            mxlReleaseFlowWriter(instance, writer);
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
