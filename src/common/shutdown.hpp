// SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
// SPDX-License-Identifier: Apache-2.0

#ifndef MXL_NMOS_EXAMPLE_SHUTDOWN_HPP
#define MXL_NMOS_EXAMPLE_SHUTDOWN_HPP

namespace mxl_nmos_example
{
    void install_shutdown_handlers();
    void request_shutdown(int exit_code);
    int wait_for_shutdown();
}

#endif
