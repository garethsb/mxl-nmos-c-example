// SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
// SPDX-License-Identifier: Apache-2.0

#include <cstdlib>
#include <iostream>
#include <string_view>

#include <mxl/mxl.h>
#include <nvnmos.h>

namespace
{
void print_usage(char const* program)
{
    std::cout << "Usage: " << program << " [--help] [--version]\n";
}
}

int main(int argc, char* argv[])
{
    if (argc > 2)
    {
        print_usage(argv[0]);
        return EXIT_FAILURE;
    }
    if (argc == 2 && std::string_view{argv[1]} == "--help")
    {
        print_usage(argv[0]);
        return EXIT_SUCCESS;
    }
    if (argc == 2 && std::string_view{argv[1]} != "--version")
    {
        print_usage(argv[0]);
        return EXIT_FAILURE;
    }

    mxlVersionType version{};
    if (mxlGetVersion(&version) != MXL_STATUS_OK)
    {
        std::cerr << "Unable to query the MXL SDK version\n";
        return EXIT_FAILURE;
    }

    char node_id[NVNMOS_ID_LEN]{};
    if (!nmos_make_node_id("mxl-nmos-consumer", node_id, sizeof node_id))
    {
        std::cerr << "Unable to call NvNmos\n";
        return EXIT_FAILURE;
    }

    std::cout << "MXL " << version.full << ", NvNmos node ID " << node_id << '\n';
    return EXIT_SUCCESS;
}
