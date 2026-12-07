// SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
// SPDX-License-Identifier: Apache-2.0

#include "options.hpp"
#include <cstdlib>
#include <iostream>
#include <string>
#include <string_view>
#include "uuid.hpp"

namespace mxl_nmos_example
{
    void print_usage(char const* program)
    {
        std::cout << "Usage: " << program << " --domain PATH [--domain-id UUID] [--http-port N] [--host-address IP]"
                  << " [--help] [--version]\n";
    }

    ParseResult parse_options(int argc, char** argv, Options& options, std::string& error)
    {
        options = Options{};
        for (int i = 1; i < argc; ++i)
        {
            std::string_view const arg{argv[i]};
            auto need_value = [&](char const* name) -> char const*
            {
                if (i + 1 >= argc)
                {
                    error = std::string(name) + " requires a value";
                    return nullptr;
                }
                return argv[++i];
            };

            if (arg == "--help" || arg == "-h")
            {
                options.help = true;
                continue;
            }
            if (arg == "--version")
            {
                options.version = true;
                continue;
            }
            if (arg == "--domain")
            {
                char const* value = need_value("--domain");
                if (value == nullptr)
                {
                    return ParseResult::error;
                }
                options.domain_path = value;
                continue;
            }
            if (arg == "--domain-id")
            {
                char const* value = need_value("--domain-id");
                if (value == nullptr)
                {
                    return ParseResult::error;
                }
                if (!is_uuid(value))
                {
                    error = "invalid --domain-id UUID";
                    return ParseResult::error;
                }
                options.domain_id = std::string{value};
                continue;
            }
            if (arg == "--http-port")
            {
                char const* value = need_value("--http-port");
                if (value == nullptr)
                {
                    return ParseResult::error;
                }
                char* end = nullptr;
                unsigned long const port = std::strtoul(value, &end, 10);
                if (end == value || *end != '\0' || port == 0 || port > 65535)
                {
                    error = "invalid --http-port";
                    return ParseResult::error;
                }
                options.http_port = static_cast<unsigned int>(port);
                options.http_port_set = true;
                continue;
            }
            if (arg == "--host-address")
            {
                char const* value = need_value("--host-address");
                if (value == nullptr)
                {
                    return ParseResult::error;
                }
                options.host_address = value;
                continue;
            }

            error = "unrecognised argument: " + std::string(arg);
            return ParseResult::error;
        }

        if (options.help)
        {
            return ParseResult::help;
        }
        if (options.version)
        {
            return ParseResult::version;
        }
        if (options.domain_path.empty())
        {
            error = "--domain is required";
            return ParseResult::error;
        }
        return ParseResult::ok;
    }
}
