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
    /**
     * A thread that reads an MXL flow and prints progress. It opens a new flow reader when the writer replaces the flow, and waits
     * if the flow does not exist at that time. It stops if the new flow has the wrong data format. An unexpected
     * MXL status requests a shutdown with EXIT_FAILURE.
     */
    class FlowReaderThread
    {
    public:
        /**
         * \param[in] instance The MXL instance, which must outlive this object.
         * \param[in] video true to read video grains, false to read audio samples.
         */
        FlowReaderThread(mxlInstance instance, bool video);
        FlowReaderThread(FlowReaderThread const&) = delete;
        FlowReaderThread& operator=(FlowReaderThread const&) = delete;

        /** Stop the thread. */
        ~FlowReaderThread();

        /**
         * Open a flow and start reading it, after stopping any thread that is already running.
         * \param[in] flow_id The MXL flow id.
         * \return false if the flow could not be opened, for example because it does not exist, or has the wrong data format. No
         * thread runs in that case.
         */
        bool start(std::string const& flow_id);

        /** Stop the thread and wait for it to release the flow reader. */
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
