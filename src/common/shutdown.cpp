// SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
// SPDX-License-Identifier: Apache-2.0

#include "shutdown.hpp"
#include <chrono>
#include <csignal>
#include <atomic>
#include <thread>

namespace mxl_nmos_example
{
    namespace
    {
        std::atomic<bool> g_interrupt{false};

        void on_signal(int)
        {
            g_interrupt.store(true);
        }
    }

    void install_shutdown_handlers()
    {
        struct sigaction action{};
        action.sa_handler = on_signal;
        sigemptyset(&action.sa_mask);
        sigaction(SIGINT, &action, nullptr);
        sigaction(SIGTERM, &action, nullptr);
    }

    void wait_for_shutdown()
    {
        while (!g_interrupt.load())
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
    }
}
