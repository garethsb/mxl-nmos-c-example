// SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
// SPDX-License-Identifier: Apache-2.0

#ifndef MXL_NMOS_EXAMPLE_OPTIONS_HPP
#define MXL_NMOS_EXAMPLE_OPTIONS_HPP

#include <optional>
#include <string>

namespace mxl_nmos_example
{
    /** The command-line options, which are the same for the producer and the consumer. */
    struct Options
    {
        bool help = false;                      ///< --help or -h was given.
        bool version = false;                   ///< --version was given.
        std::string domain_path;                ///< --domain, the MXL domain directory.
        std::optional<std::string> domain_id;   ///< --domain-id, the MXL domain UUID to advertise.
        unsigned int http_port = 18080;         ///< --http-port, the port for the NMOS APIs.
        bool http_port_set = false;             ///< --http-port was given, so the consumer does not use its own default.
        std::string host_address = "127.0.0.1"; ///< --host-address, the address that the Node advertises.
    };

    /** The result of parse_options(). */
    enum class ParseResult
    {
        ok,      ///< Run the application.
        help,    ///< Print the usage and exit.
        version, ///< Print the versions and exit.
        error,   ///< Print the error and the usage, and exit with a failure code.
    };

    /**
     * Print the command-line usage.
     * \param[in] program The program name.
     */
    void print_usage(char const* program);

    /**
     * Parse the command line.
     * \param[in] argc The argument count from main().
     * \param[in] argv The arguments from main().
     * \param[out] options The parsed options.
     * \param[out] error Why the command line is invalid.
     * \return What the application does next.
     */
    ParseResult parse_options(int argc, char** argv, Options& options, std::string& error);
}

#endif
