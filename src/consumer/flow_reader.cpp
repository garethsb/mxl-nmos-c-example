// SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
// SPDX-License-Identifier: Apache-2.0

#include "flow_reader.hpp"
#include <chrono>
#include <cstdint>
#include <functional>
#include <iostream>
#include <optional>
#include <mxl/flow.h>
#include <mxl/time.h>
#include "common/pattern.hpp"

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

        bool flow_reader_gone(mxlStatus status)
        {
            return (status == MXL_ERR_FLOW_INVALID) || (status == MXL_ERR_INVALID_FLOW_READER) || (status == MXL_ERR_FLOW_NOT_FOUND);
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
            auto last_index = std::optional<std::uint64_t>{};
            auto last_timeout = std::chrono::steady_clock::time_point{};
            while (!stop.load())
            {
                mxlFlowReader reader = nullptr;
                if (!open_flow_reader(instance, stop, flow_id, &reader))
                {
                    return;
                }
                while (!stop.load())
                {
                    auto runtime = mxlFlowRuntimeInfo{};
                    auto status = mxlFlowReaderGetRuntimeInfo(reader, &runtime);
                    if (flow_reader_gone(status))
                    {
                        break;
                    }
                    if ((status != MXL_STATUS_OK) || (runtime.headIndex == 0))
                    {
                        mxlSleepForNs(20'000'000);
                        continue;
                    }
                    if (last_index && (runtime.headIndex == *last_index))
                    {
                        auto active = false;
                        if ((mxlIsFlowActive(instance, flow_id.c_str(), &active) != MXL_STATUS_OK) || !active)
                        {
                            break;
                        }
                        mxlSleepForNs(20'000'000);
                        continue;
                    }
                    auto grain = mxlGrainInfo{};
                    std::uint8_t* payload = nullptr;
                    status = mxlFlowReaderGetGrain(reader, runtime.headIndex, 500'000'000, &grain, &payload);
                    if (flow_reader_gone(status))
                    {
                        break;
                    }
                    if (status == MXL_ERR_TIMEOUT)
                    {
                        maybe_log(last_timeout, "video timeout waiting for grain");
                        continue;
                    }
                    if (status != MXL_STATUS_OK)
                    {
                        maybe_log(last_timeout, "video reader error");
                        mxlSleepForNs(50'000'000);
                        continue;
                    }
                    last_index = runtime.headIndex;
                    ++grains;
                    auto const nonzero = payload_nonzero(payload, grain.grainSize);
                    if ((grains == 1) || ((grains % 25) == 0))
                    {
                        std::cout
                            << "video grains=" << grains << " last_index=" << grain.index << (nonzero ? " payload=nonzero" : " payload=zero") << '\n';
                        std::cout.flush();
                    }
                }
                mxlReleaseFlowReader(instance, reader);
            }
        }

        void audio_loop(mxlInstance instance, std::string const& flow_id, std::atomic<bool> const& stop)
        {
            auto const batch = static_cast<std::size_t>(kAudioBatchSamples);
            auto samples = std::uint64_t{0};
            auto last_index = std::optional<std::uint64_t>{};
            auto last_timeout = std::chrono::steady_clock::time_point{};
            while (!stop.load())
            {
                mxlFlowReader reader = nullptr;
                if (!open_flow_reader(instance, stop, flow_id, &reader))
                {
                    return;
                }
                while (!stop.load())
                {
                    auto runtime = mxlFlowRuntimeInfo{};
                    auto status = mxlFlowReaderGetRuntimeInfo(reader, &runtime);
                    if (flow_reader_gone(status))
                    {
                        break;
                    }
                    if ((status != MXL_STATUS_OK) || (runtime.headIndex < batch))
                    {
                        mxlSleepForNs(10'000'000);
                        continue;
                    }
                    if (last_index && (runtime.headIndex == *last_index))
                    {
                        auto active = false;
                        if ((mxlIsFlowActive(instance, flow_id.c_str(), &active) != MXL_STATUS_OK) || !active)
                        {
                            break;
                        }
                        mxlSleepForNs(10'000'000);
                        continue;
                    }
                    auto slices = mxlWrappedMultiBufferSlice{};
                    status = mxlFlowReaderGetSamples(reader, runtime.headIndex, batch, 500'000'000, &slices);
                    if (flow_reader_gone(status))
                    {
                        break;
                    }
                    if ((status == MXL_ERR_TIMEOUT) || (status == MXL_ERR_OUT_OF_RANGE_TOO_EARLY))
                    {
                        maybe_log(last_timeout, "audio timeout waiting for samples");
                        continue;
                    }
                    if (status != MXL_STATUS_OK)
                    {
                        maybe_log(last_timeout, "audio reader error");
                        mxlSleepForNs(50'000'000);
                        continue;
                    }
                    last_index = runtime.headIndex;
                    samples += batch;
                    auto const nonzero = samples_nonzero(slices);
                    if ((samples == batch) || ((samples % (batch * 10)) == 0))
                    {
                        std::cout << "audio samples=" << samples << " last_index=" << runtime.headIndex
                                  << (nonzero ? " payload=nonzero" : " payload=zero") << '\n';
                        std::cout.flush();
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
