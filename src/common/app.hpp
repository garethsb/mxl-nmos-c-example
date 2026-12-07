// SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
// SPDX-License-Identifier: Apache-2.0

#ifndef MXL_NMOS_EXAMPLE_APP_HPP
#define MXL_NMOS_EXAMPLE_APP_HPP

namespace mxl_nmos_example
{
    /**
     * Print the MXL SDK version and an NvNmos Node id, to show that both libraries load and can be called.
     * \param[in] node_name The name from which NvNmos derives the Node id.
     * \return EXIT_SUCCESS, or EXIT_FAILURE if either library call fails.
     */
    int print_versions(char const* node_name);
}

#endif
