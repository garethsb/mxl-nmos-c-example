// SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
// SPDX-License-Identifier: Apache-2.0

#include "flow_reader.hpp"
#include <cstdint>
#include <cstdlib>
#include <algorithm>
#include <functional>
#include <iostream>
#include <memory>
#include <mxl/flow.h>
#include <mxl/time.h>
#include "common/mxl_status.hpp"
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

        // Wait for the flow to exist. Print the first failure, and again only when the status changes.
        bool open_flow_reader(mxlInstance instance, std::atomic<bool> const& stop, std::string const& flow_id, mxlFlowReader* reader)
        {
            auto last_status = MXL_STATUS_OK;
            while (!stop.load())
            {
                auto const status = mxlCreateFlowReader(instance, flow_id.c_str(), "{}", reader);
                if (status == MXL_STATUS_OK)
                {
                    return true;
                }
                // Trying again does not help with these.
                if ((status == MXL_ERR_INVALID_ARG) || (status == MXL_ERR_PERMISSION_DENIED) || (status == MXL_ERR_UNSUPPORTED_OPERATION))
                {
                    std::cerr << "cannot open flow " << flow_id << ": " << status_name(status) << "; reader stopped\n";
                    return false;
                }
                if (status != last_status)
                {
                    std::cerr << "cannot open flow " << flow_id << ": " << status_name(status) << "; trying again\n";
                    last_status = status;
                }
                // The MXL SDK logs every failure except a missing flow, so try less often for those.
                mxlSleepForNs((status == MXL_ERR_FLOW_NOT_FOUND) ? 50'000'000 : 500'000'000);
            }
            return false;
        }

        void video_loop(mxlInstance instance, std::string const& flow_id, std::atomic<bool> const& stop)
        {
            auto grains = std::uint64_t{0};
            while (!stop.load())
            {
                mxlFlowReader handle = nullptr;
                if (!open_flow_reader(instance, stop, flow_id, &handle))
                {
                    return;
                }
                auto const reader = std::unique_ptr<mxlFlowReader_t, FlowReaderDeleter>{handle, FlowReaderDeleter{instance}};
                auto config = mxlFlowConfigInfo{};
                auto status = mxlFlowReaderGetConfigInfo(reader.get(), &config);
                if (status != MXL_STATUS_OK)
                {
                    std::cerr << "failed to get video flow config: " << status_name(status) << '\n';
                    request_shutdown(EXIT_FAILURE);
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
                        break;
                    }
                    else
                    {
                        std::cerr << "failed to read video grain: " << status_name(status) << '\n';
                        request_shutdown(EXIT_FAILURE);
                        return;
                    }
                }
            }
        }

        void audio_loop(mxlInstance instance, std::string const& flow_id, std::atomic<bool> const& stop)
        {
            auto samples = std::uint64_t{0};
            while (!stop.load())
            {
                mxlFlowReader handle = nullptr;
                if (!open_flow_reader(instance, stop, flow_id, &handle))
                {
                    return;
                }
                auto const reader = std::unique_ptr<mxlFlowReader_t, FlowReaderDeleter>{handle, FlowReaderDeleter{instance}};
                auto config = mxlFlowConfigInfo{};
                auto status = mxlFlowReaderGetConfigInfo(reader.get(), &config);
                if (status != MXL_STATUS_OK)
                {
                    std::cerr << "failed to get audio flow config: " << status_name(status) << '\n';
                    request_shutdown(EXIT_FAILURE);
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
                        break;
                    }
                    else
                    {
                        std::cerr << "failed to read audio samples: " << status_name(status) << '\n';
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

    void FlowReaderThread::start(std::string const& flow_id)
    {
        auto const lock = std::scoped_lock{mutex_};
        stop_.store(true);
        if (thread_.joinable())
        {
            thread_.join();
        }
        stop_.store(false);
        thread_ = std::thread(video_ ? video_loop : audio_loop, instance_, flow_id, std::cref(stop_));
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
