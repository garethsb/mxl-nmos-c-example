// SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
// SPDX-License-Identifier: Apache-2.0

#include "flow_reader.hpp"
#include <chrono>
#include <cstdint>
#include <algorithm>
#include <functional>
#include <iostream>
#include <mxl/flow.h>
#include <mxl/time.h>

namespace mxl_nmos_example
{
    namespace
    {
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

        void maybe_log(std::chrono::steady_clock::time_point& last, char const* line)
        {
            auto const now = std::chrono::steady_clock::now();
            if ((now - last) < std::chrono::seconds(1))
            {
                return;
            }
            last = now;
            std::cout << line << '\n';
            std::cout.flush();
        }

        bool open_flow_reader(mxlInstance instance, std::atomic<bool> const& stop, std::string const& flow_id, mxlFlowReader* reader)
        {
            while (!stop.load())
            {
                if (mxlCreateFlowReader(instance, flow_id.c_str(), "{}", reader) == MXL_STATUS_OK)
                {
                    return true;
                }
                mxlSleepForNs(50'000'000);
            }
            return false;
        }

        void video_loop(mxlInstance instance, std::string const& flow_id, std::atomic<bool> const& stop)
        {
            auto grains = std::uint64_t{0};
            auto last_error = std::chrono::steady_clock::time_point{};
            while (!stop.load())
            {
                mxlFlowReader reader = nullptr;
                if (!open_flow_reader(instance, stop, flow_id, &reader))
                {
                    return;
                }
                auto config = mxlFlowConfigInfo{};
                if (mxlFlowReaderGetConfigInfo(reader, &config) != MXL_STATUS_OK)
                {
                    maybe_log(last_error, "video reader error");
                    mxlReleaseFlowReader(instance, reader);
                    mxlSleepForNs(50'000'000);
                    continue;
                }
                auto const rate = config.common.grainRate;
                auto index = mxlGetCurrentIndex(&rate);
                while (!stop.load())
                {
                    auto grain = mxlGrainInfo{};
                    std::uint8_t* payload = nullptr;
                    auto const status = mxlFlowReaderGetGrain(reader, index, mxlGetNsUntilIndex(index + 1, &rate), &grain, &payload);
                    if (status == MXL_STATUS_OK)
                    {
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
                        index = mxlGetCurrentIndex(&rate);
                    }
                    else if (status == MXL_ERR_FLOW_INVALID)
                    {
                        break;
                    }
                    else
                    {
                        maybe_log(last_error, "video reader error");
                        mxlSleepForNs(50'000'000);
                    }
                }
                mxlReleaseFlowReader(instance, reader);
            }
        }

        void audio_loop(mxlInstance instance, std::string const& flow_id, std::atomic<bool> const& stop)
        {
            auto samples = std::uint64_t{0};
            auto last_error = std::chrono::steady_clock::time_point{};
            while (!stop.load())
            {
                mxlFlowReader reader = nullptr;
                if (!open_flow_reader(instance, stop, flow_id, &reader))
                {
                    return;
                }
                auto config = mxlFlowConfigInfo{};
                if (mxlFlowReaderGetConfigInfo(reader, &config) != MXL_STATUS_OK)
                {
                    maybe_log(last_error, "audio reader error");
                    mxlReleaseFlowReader(instance, reader);
                    mxlSleepForNs(50'000'000);
                    continue;
                }
                auto const rate = config.common.grainRate;
                auto const window = std::size_t{std::max(config.common.maxSyncBatchSizeHint, 48U)};
                // Index is the end of the window.
                auto index = mxlGetCurrentIndex(&rate);
                while (!stop.load())
                {
                    auto slices = mxlWrappedMultiBufferSlice{};
                    auto const status = mxlFlowReaderGetSamples(reader, index, window, mxlGetNsUntilIndex(index + window, &rate), &slices);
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
                        maybe_log(last_error, "audio reader error");
                        mxlSleepForNs(50'000'000);
                    }
                }
                mxlReleaseFlowReader(instance, reader);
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
