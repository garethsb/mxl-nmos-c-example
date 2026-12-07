// SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
// SPDX-License-Identifier: Apache-2.0

#ifndef MXL_NMOS_EXAMPLE_SHUTDOWN_HPP
#define MXL_NMOS_EXAMPLE_SHUTDOWN_HPP

namespace mxl_nmos_example
{
    /** Make SIGINT and SIGTERM request a shutdown with EXIT_SUCCESS. */
    void install_shutdown_handlers();

    /**
     * Request a shutdown from any thread. The main thread returns from wait_for_shutdown().
     * \param[in] exit_code The exit code for wait_for_shutdown() to return.
     */
    void request_shutdown(int exit_code);

    /**
     * Wait until a signal or request_shutdown() requests a shutdown.
     * \return EXIT_SUCCESS after a signal, otherwise the exit code passed to request_shutdown().
     */
    int wait_for_shutdown();
}

#endif
