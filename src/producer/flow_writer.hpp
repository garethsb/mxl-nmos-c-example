// SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
// SPDX-License-Identifier: Apache-2.0

#ifndef MXL_NMOS_EXAMPLE_FLOW_WRITER_HPP
#define MXL_NMOS_EXAMPLE_FLOW_WRITER_HPP

#include <atomic>
#include <mutex>
#include <string>
#include <thread>
#include <mxl/mxl.h>

namespace mxl_nmos_example
{
    class FlowWriterThread
    {
    public:
        FlowWriterThread(mxlInstance instance, std::string flow_def, bool video);
        FlowWriterThread(FlowWriterThread const&) = delete;
        FlowWriterThread& operator=(FlowWriterThread const&) = delete;
        ~FlowWriterThread();

        void start();
        void stop();

    private:
        mxlInstance instance_;
        std::string flow_def_;
        bool video_;
        std::mutex mutex_;
        std::atomic<bool> stop_{false};
        std::thread thread_;
    };
}

#endif
