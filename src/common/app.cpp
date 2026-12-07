// SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
// SPDX-License-Identifier: Apache-2.0

#include "app.hpp"
#include <cstdlib>
#include <iostream>
#include <nvnmos.h>
#include <mxl/mxl.h>

namespace mxl_nmos_example
{
    int print_versions(char const* node_name)
    {
        auto version = mxlVersionType{};
        if (mxlGetVersion(&version) != MXL_STATUS_OK)
        {
            std::cerr << "Unable to query the MXL SDK version\n";
            return EXIT_FAILURE;
        }

        char node_id[NVNMOS_ID_LEN]{};
        if (!nmos_make_node_id(node_name, node_id, sizeof node_id))
        {
            std::cerr << "Unable to call NvNmos\n";
            return EXIT_FAILURE;
        }

        std::cout << "MXL " << version.full << ", NvNmos node ID " << node_id << '\n';
        return EXIT_SUCCESS;
    }
}
