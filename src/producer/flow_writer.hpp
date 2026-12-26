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
    /**
     * A thread that creates an MXL flow writer and writes one grain or one batch of samples each time the MXL clock reaches the
     * next index. A failed MXL call requests a shutdown with EXIT_FAILURE.
     */
    class FlowWriterThread
    {
    public:
        /**
         * \param[in] instance The MXL instance, which must outlive this object.
         * \param[in] flow_def The MXL flow definition.
         * \param[in] video true to write v210 colour bars, false to write a float32 tone.
         */
        FlowWriterThread(mxlInstance instance, std::string flow_def, bool video);
        FlowWriterThread(FlowWriterThread const&) = delete;
        FlowWriterThread& operator=(FlowWriterThread const&) = delete;

        /** Stop the thread. */
        ~FlowWriterThread();

        /**
         * Create the flow writer and start the thread, unless it is already running.
         * \return false if the flow writer could not be created.
         */
        bool start();

        /** Stop the thread and wait for it to release the flow writer. */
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
