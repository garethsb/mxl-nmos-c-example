// SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
// SPDX-License-Identifier: Apache-2.0

#ifndef MXL_NMOS_EXAMPLE_OPTIONS_HPP
#define MXL_NMOS_EXAMPLE_OPTIONS_HPP

#include <optional>
#include <string>

namespace mxl_nmos_example
{
    struct Options
    {
        bool help = false;
        bool version = false;
        std::string domain_path;
        std::optional<std::string> domain_id;
        unsigned int http_port = 18080;
        bool http_port_set = false;
        std::string host_address = "127.0.0.1";
    };

    enum class ParseResult
    {
        ok,
        help,
        version,
        error,
    };

    void print_usage(char const* program);

    ParseResult parse_options(int argc, char** argv, Options& options, std::string& error);
}

#endif
