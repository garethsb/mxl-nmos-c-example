// SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
// SPDX-License-Identifier: Apache-2.0

#ifndef MXL_NMOS_EXAMPLE_FLOW_READER_HPP
#define MXL_NMOS_EXAMPLE_FLOW_READER_HPP

#include <atomic>
#include <mutex>
#include <string>
#include <thread>
#include <mxl/mxl.h>

namespace mxl_nmos_example
{
    class FlowReaderThread
    {
    public:
        FlowReaderThread(mxlInstance instance, bool video);
        FlowReaderThread(FlowReaderThread const&) = delete;
        FlowReaderThread& operator=(FlowReaderThread const&) = delete;
        ~FlowReaderThread();

        void start(std::string const& flow_id);
        void stop();

    private:
        mxlInstance instance_;
        bool video_;
        std::mutex mutex_;
        std::atomic<bool> stop_{false};
        std::thread thread_;
    };
}

#endif
