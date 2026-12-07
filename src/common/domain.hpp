// SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
// SPDX-License-Identifier: Apache-2.0

#ifndef MXL_NMOS_EXAMPLE_DOMAIN_HPP
#define MXL_NMOS_EXAMPLE_DOMAIN_HPP

#include <filesystem>
#include <optional>
#include <string>

namespace mxl_nmos_example
{
    constexpr inline char const* kDomainDefFileName = "domain_def.json";

    // Advertised MXL Domain UUID, or application-resolved (IS-05 mxl_domain_id null).
    struct DomainIdentity
    {
        std::optional<std::string> id;
    };

    struct DomainError
    {
        enum class Kind
        {
            none,
            read,
            parse,
            missing_id,
            invalid_uuid,
            mismatch,
        };

        Kind kind = Kind::none;
        std::string message;
    };

    // Read <domain_path>/domain_def.json when present. Absence is not an error.
    bool read_domain_def_id(std::filesystem::path const& domain_path, std::optional<std::string>& id, DomainError& error);

    // Combine an optional --domain-id with domain_def.json. The applications never
    // create that file.
    bool resolve_domain_identity(std::filesystem::path const& domain_path, std::optional<std::string> const& explicit_id, DomainIdentity& identity,
        DomainError& error);
}

#endif
