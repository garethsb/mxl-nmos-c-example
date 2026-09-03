// SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
// SPDX-License-Identifier: Apache-2.0

#include "consumer.hpp"

#include <cstdlib>
#include <iostream>
#include <string>

#include "common/app.hpp"
#include "common/domain.hpp"
#include "common/options.hpp"

int main(int argc, char* argv[])
{
    mxl_nmos_example::Options options;
    std::string error;
    switch (mxl_nmos_example::parse_options(argc, argv, options, error))
    {
        case mxl_nmos_example::ParseResult::help:
            mxl_nmos_example::print_usage(argv[0]);
            return EXIT_SUCCESS;
        case mxl_nmos_example::ParseResult::version:
            return mxl_nmos_example::print_versions("mxl-nmos-consumer");
        case mxl_nmos_example::ParseResult::error:
            std::cerr << error << '\n';
            mxl_nmos_example::print_usage(argv[0]);
            return EXIT_FAILURE;
        case mxl_nmos_example::ParseResult::ok:
            break;
    }

    if (!options.http_port_set)
    {
        options.http_port = 18081;
    }

    mxl_nmos_example::DomainIdentity identity;
    mxl_nmos_example::DomainError domain_error;
    if (!mxl_nmos_example::resolve_domain_identity(options.domain_path, options.domain_id, identity, domain_error))
    {
        std::cerr << domain_error.message << '\n';
        return EXIT_FAILURE;
    }

    return mxl_nmos_example::run_consumer(options, identity);
}
