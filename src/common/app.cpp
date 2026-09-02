// SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
// SPDX-License-Identifier: Apache-2.0

#include "app.hpp"

#include <cstdlib>
#include <iostream>
#include <string>

#include <mxl/mxl.h>
#include <nvnmos.h>

#include "domain.hpp"
#include "flow_def.hpp"
#include "options.hpp"

namespace mxl_nmos_example
{
namespace
{
int print_versions(char const* node_name)
{
    mxlVersionType version{};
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

int run_example_app(char const* program, char const* node_name, bool producer, int argc, char** argv)
{
    Options options;
    std::string error;
    switch (parse_options(argc, argv, options, error))
    {
        case ParseResult::help:
            print_usage(program);
            return EXIT_SUCCESS;
        case ParseResult::version:
            return print_versions(node_name);
        case ParseResult::error:
            std::cerr << error << '\n';
            print_usage(program);
            return EXIT_FAILURE;
        case ParseResult::ok:
            break;
    }

    DomainIdentity identity;
    DomainError domain_error;
    if (!resolve_domain_identity(options.domain_path, options.domain_id, identity, domain_error))
    {
        std::cerr << domain_error.message << '\n';
        return EXIT_FAILURE;
    }

    if (print_versions(node_name) != EXIT_SUCCESS)
    {
        return EXIT_FAILURE;
    }

    if (identity.id)
    {
        std::cout << "MXL domain id " << *identity.id << '\n';
    }
    else
    {
        std::cout << "MXL domain id is application-resolved (IS-05 mxl_domain_id null)\n";
    }

    if (producer)
    {
        std::cout << "video sender flow id " << kVideoFlowId << '\n';
        std::cout << "audio sender flow id " << kAudioFlowId << '\n';
    }
    else
    {
        std::cout << "receiver flow ids are supplied by IS-05\n";
    }

    return EXIT_SUCCESS;
}
}
