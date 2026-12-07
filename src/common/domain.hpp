// SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
// SPDX-License-Identifier: Apache-2.0

#ifndef MXL_NMOS_EXAMPLE_DOMAIN_HPP
#define MXL_NMOS_EXAMPLE_DOMAIN_HPP

#include <filesystem>
#include <optional>
#include <string>

namespace mxl_nmos_example
{
    /** The file in an MXL domain directory that can give the domain a UUID. */
    constexpr inline char const* kDomainDefFileName = "domain_def.json";

    /** The MXL domain that the applications advertise in their NMOS transport files. */
    struct DomainIdentity
    {
        /**
         * The domain UUID. When it is empty, the transport files have a null mxl_domain_id, which tells an IS-05 controller that
         * the application resolves the domain itself.
         */
        std::optional<std::string> id;
    };

    /** Why the domain identity could not be resolved. */
    struct DomainError
    {
        /** The kind of failure. */
        enum class Kind
        {
            none,         ///< No error.
            read,         ///< domain_def.json exists but could not be read.
            parse,        ///< domain_def.json is not valid JSON, or not an object.
            missing_id,   ///< domain_def.json has no id.
            invalid_uuid, ///< The id in domain_def.json is not a UUID.
            mismatch,     ///< --domain-id differs from the id in domain_def.json.
        };

        Kind kind = Kind::none; ///< The kind of failure.
        std::string message;    ///< A description to print.
    };

    /**
     * Read the domain id from domain_def.json in the domain directory.
     * \param[in] domain_path The MXL domain directory.
     * \param[out] id The id, or empty when the file does not exist.
     * \param[out] error Why the file could not be used.
     * \return true if the file does not exist or has a valid id.
     */
    bool read_domain_def_id(std::filesystem::path const& domain_path, std::optional<std::string>& id, DomainError& error);

    /**
     * Combine an optional --domain-id with the id in domain_def.json. The applications never create domain_def.json.
     * \param[in] domain_path The MXL domain directory.
     * \param[in] explicit_id The value of --domain-id, if given.
     * \param[out] identity The id from domain_def.json if it exists, otherwise explicit_id.
     * \param[out] error Why the identity could not be resolved.
     * \return false if domain_def.json cannot be used or its id differs from explicit_id.
     */
    bool resolve_domain_identity(std::filesystem::path const& domain_path, std::optional<std::string> const& explicit_id, DomainIdentity& identity,
        DomainError& error);
}

#endif
