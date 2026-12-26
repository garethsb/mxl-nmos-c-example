// SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
// SPDX-License-Identifier: Apache-2.0

#include "flow_reader.hpp"
#include <cstdint>
#include <cstdlib>
#include <algorithm>
#include <functional>
#include <iostream>
#include <memory>
#include <utility>
#include <mxl/dataformat.h>
#include <mxl/flow.h>
#include <mxl/time.h>
#include "common/shutdown.hpp"

namespace mxl_nmos_example
{
    namespace
    {
        // Releases a flow reader. mxlReleaseFlowReader also needs the instance, so the deleter holds it.
        struct FlowReaderDeleter
        {
            mxlInstance instance;

            void operator()(mxlFlowReader reader) const
            {
                mxlReleaseFlowReader(instance, reader);
            }
        };

        using FlowReaderPtr = std::unique_ptr<mxlFlowReader_t, FlowReaderDeleter>;

        bool payload_nonzero(std::uint8_t const* data, std::uint32_t size)
        {
            if ((data == nullptr) || (size == 0))
            {
                return false;
            }
            for (auto i = std::uint32_t{0}; i < size; ++i)
            {
                if (data[i] != 0)
                {
                    return true;
                }
            }
            return false;
        }

        bool samples_nonzero(mxlWrappedMultiBufferSlice const& slices)
        {
            for (auto ch = std::size_t{0}; ch < slices.count; ++ch)
            {
                for (auto const& part : slices.base.fragments)
                {
                    if ((part.pointer == nullptr) || (part.size == 0))
                    {
                        continue;
                    }
                    auto const* bytes = static_cast<std::uint8_t const*>(part.pointer) + (ch * slices.stride);
                    for (auto i = std::size_t{0}; i < part.size; ++i)
                    {
                        if (bytes[i] != 0)
                        {
                            return true;
                        }
                    }
                }
            }
            return false;
        }

        mxlStatus open_flow_reader(mxlInstance instance, std::string const& flow_id, FlowReaderPtr& reader)
        {
            mxlFlowReader handle = nullptr;
            auto const status = mxlCreateFlowReader(instance, flow_id.c_str(), "{}", &handle);
            if (status == MXL_STATUS_OK)
            {
                reader = FlowReaderPtr{handle, FlowReaderDeleter{instance}};
            }
            return status;
        }

        // Check that a flow has the data format that the reader needs, and print an error if not.
        bool has_format(mxlFlowConfigInfo const& config, bool video, std::string const& flow_id)
        {
            if (config.common.format == (video ? MXL_DATA_FORMAT_VIDEO : MXL_DATA_FORMAT_AUDIO))
            {
                return true;
            }
            std::cerr << "flow " << flow_id << " is not " << (video ? "a video" : "an audio") << " flow\n";
            return false;
        }

        // Wait for the writer to create the flow again.
        bool reopen_flow_reader(mxlInstance instance, std::atomic<bool> const& stop, std::string const& flow_id, FlowReaderPtr& reader)
        {
            while (!stop.load())
            {
                if (open_flow_reader(instance, flow_id, reader) == MXL_STATUS_OK)
                {
                    return true;
                }
                mxlSleepForNs(50'000'000);
            }
            return false;
        }

        void video_loop(FlowReaderPtr reader, mxlInstance instance, std::string const& flow_id, std::atomic<bool> const& stop)
        {
            auto grains = std::uint64_t{0};
            while (!stop.load())
            {
                if ((reader == nullptr) && !reopen_flow_reader(instance, stop, flow_id, reader))
                {
                    return;
                }
                auto config = mxlFlowConfigInfo{};
                auto status = mxlFlowReaderGetConfigInfo(reader.get(), &config);
                if (status != MXL_STATUS_OK)
                {
                    std::cerr << "failed to get video flow config: status " << status << '\n';
                    request_shutdown(EXIT_FAILURE);
                    return;
                }
                // The writer can replace the flow with one of another format. Stop only this reader, so that the other receiver keeps
                // working.
                if (!has_format(config, true, flow_id))
                {
                    return;
                }
                // Start at the index for the current time, then ask for each grain in turn.
                auto const rate = config.common.grainRate;
                auto index = mxlGetCurrentIndex(&rate);
                while (!stop.load())
                {
                    auto grain = mxlGrainInfo{};
                    std::uint8_t* payload = nullptr;
                    // Block until the grain is committed. The deadline is when the next grain is due, so a missing grain does not
                    // stall the reader.
                    status = mxlFlowReaderGetGrain(reader.get(), index, mxlGetNsUntilIndex(index + 1, &rate), &grain, &payload);
                    if (status == MXL_STATUS_OK)
                    {
                        // A writer that has no media for an index commits a grain marked invalid, so that the ring buffer still moves forward.
                        if ((grain.flags & MXL_GRAIN_FLAG_INVALID) == 0)
                        {
                            ++grains;
                            auto const nonzero = payload_nonzero(payload, grain.grainSize);
                            if ((grains == 1) || ((grains % 25) == 0))
                            {
                                std::cout << "video grains=" << grains << " last_index=" << grain.index
                                          << (nonzero ? " payload=nonzero" : " payload=zero") << '\n';
                                std::cout.flush();
                            }
                        }
                        ++index;
                    }
                    else if ((status == MXL_ERR_OUT_OF_RANGE_TOO_EARLY) || (status == MXL_ERR_OUT_OF_RANGE_TOO_LATE))
                    {
                        // The grain was not committed by the deadline, or it has already left the ring buffer. Start again at
                        // the index for the current time.
                        index = mxlGetCurrentIndex(&rate);
                    }
                    else if (status == MXL_ERR_FLOW_INVALID)
                    {
                        // The writer has replaced the flow, for example after a restart. Open a new reader.
                        reader.reset();
                        break;
                    }
                    else
                    {
                        std::cerr << "failed to read video grain: status " << status << '\n';
                        request_shutdown(EXIT_FAILURE);
                        return;
                    }
                }
            }
        }

        void audio_loop(FlowReaderPtr reader, mxlInstance instance, std::string const& flow_id, std::atomic<bool> const& stop)
        {
            auto samples = std::uint64_t{0};
            while (!stop.load())
            {
                if ((reader == nullptr) && !reopen_flow_reader(instance, stop, flow_id, reader))
                {
                    return;
                }
                auto config = mxlFlowConfigInfo{};
                auto status = mxlFlowReaderGetConfigInfo(reader.get(), &config);
                if (status != MXL_STATUS_OK)
                {
                    std::cerr << "failed to get audio flow config: status " << status << '\n';
                    request_shutdown(EXIT_FAILURE);
                    return;
                }
                // The writer can replace the flow with one of another format. Stop only this reader, so that the other receiver keeps
                // working.
                if (!has_format(config, false, flow_id))
                {
                    return;
                }
                auto const rate = config.common.grainRate;
                // Read the batch size that the flow configuration suggests, and at least 48 samples (1 ms at 48 kHz).
                auto const window = std::size_t{std::max(config.common.maxSyncBatchSizeHint, 48U)};
                // For continuous flows, the index passed to MXL is the last sample of the window.
                auto index = mxlGetCurrentIndex(&rate);
                while (!stop.load())
                {
                    // Block until the window is committed, or until the next window is due.
                    auto slices = mxlWrappedMultiBufferSlice{};
                    status = mxlFlowReaderGetSamples(reader.get(), index, window, mxlGetNsUntilIndex(index + window, &rate), &slices);
                    if (status == MXL_STATUS_OK)
                    {
                        samples += window;
                        auto const nonzero = samples_nonzero(slices);
                        if ((samples == window) || ((samples % (window * 10)) == 0))
                        {
                            std::cout
                                << "audio samples=" << samples << " last_index=" << index << (nonzero ? " payload=nonzero" : " payload=zero") << '\n';
                            std::cout.flush();
                        }
                        index += window;
                    }
                    else if ((status == MXL_ERR_OUT_OF_RANGE_TOO_EARLY) || (status == MXL_ERR_OUT_OF_RANGE_TOO_LATE))
                    {
                        index = mxlGetCurrentIndex(&rate);
                    }
                    else if (status == MXL_ERR_FLOW_INVALID)
                    {
                        reader.reset();
                        break;
                    }
                    else
                    {
                        std::cerr << "failed to read audio samples: status " << status << '\n';
                        request_shutdown(EXIT_FAILURE);
                        return;
                    }
                }
            }
        }
    }

    FlowReaderThread::FlowReaderThread(mxlInstance instance, bool video)
        : instance_{instance}
        , video_{video}
    {}

    FlowReaderThread::~FlowReaderThread()
    {
        stop();
    }

    bool FlowReaderThread::start(std::string const& flow_id)
    {
        auto const lock = std::scoped_lock{mutex_};
        stop_.store(true);
        if (thread_.joinable())
        {
            thread_.join();
        }
        // Open the reader on the calling thread, so that the caller knows whether the flow can be read.
        auto reader = FlowReaderPtr{nullptr, FlowReaderDeleter{instance_}};
        auto const status = open_flow_reader(instance_, flow_id, reader);
        if (status != MXL_STATUS_OK)
        {
            std::cerr << "failed to open " << (video_ ? "video" : "audio") << " flow " << flow_id << ": status " << status << '\n';
            return false;
        }
        auto config = mxlFlowConfigInfo{};
        auto const config_status = mxlFlowReaderGetConfigInfo(reader.get(), &config);
        if (config_status != MXL_STATUS_OK)
        {
            std::cerr << "failed to get " << (video_ ? "video" : "audio") << " flow config: status " << config_status << '\n';
            return false;
        }
        // A controller can connect any flow id.
        if (!has_format(config, video_, flow_id))
        {
            return false;
        }
        stop_.store(false);
        thread_ = std::thread(video_ ? video_loop : audio_loop, std::move(reader), instance_, flow_id, std::cref(stop_));
        return true;
    }

    void FlowReaderThread::stop()
    {
        auto const lock = std::scoped_lock{mutex_};
        stop_.store(true);
        if (thread_.joinable())
        {
            thread_.join();
        }
    }
}
