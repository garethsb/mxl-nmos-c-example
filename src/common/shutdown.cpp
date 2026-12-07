// SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
// SPDX-License-Identifier: Apache-2.0

#include "shutdown.hpp"
#include <chrono>
#include <csignal>
#include <cstdlib>
#include <atomic>
#include <thread>

namespace mxl_nmos_example
{
    namespace
    {
        std::atomic<bool> g_shutdown{false};
        std::atomic<int> g_exit_code{EXIT_SUCCESS};

        void on_signal(int)
        {
            g_shutdown.store(true);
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

    void request_shutdown(int exit_code)
    {
        g_exit_code.store(exit_code);
        g_shutdown.store(true);
    }

    int wait_for_shutdown()
    {
        while (!g_shutdown.load())
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
        return g_exit_code.load();
    }
}
