// SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
// SPDX-License-Identifier: Apache-2.0

#include "domain.hpp"
#include <fstream>
#include <sstream>
#include <utility>
#include "json.hpp"
#include "uuid.hpp"

namespace mxl_nmos_example
{
    namespace
    {
        std::filesystem::path domain_def_path(std::filesystem::path const& domain_path)
        {
            return domain_path / kDomainDefFileName;
        }
    }

    bool read_domain_def_id(std::filesystem::path const& domain_path, std::optional<std::string>& id, DomainError& error)
    {
        id.reset();
        error = DomainError{};

        auto const path = domain_def_path(domain_path);
        auto const file = std::ifstream{path};
        if (!file)
        {
            if (!std::filesystem::exists(path))
            {
                return true;
            }
            error.kind = DomainError::Kind::read;
            error.message = "failed to read " + path.string();
            return false;
        }

        auto buffer = std::ostringstream{};
        buffer << file.rdbuf();
        if (!file && !file.eof())
        {
            error.kind = DomainError::Kind::read;
            error.message = "failed to read " + path.string();
            return false;
        }

        auto document = picojson::value{};
        auto const parse_error = picojson::parse(document, buffer.str());
        if (!parse_error.empty())
        {
            error.kind = DomainError::Kind::parse;
            error.message = "failed to parse " + path.string() + ": " + parse_error;
            return false;
        }
        if (!document.is<picojson::object>())
        {
            error.kind = DomainError::Kind::parse;
            error.message = path.string() + " root is not a JSON object";
            return false;
        }

        auto const& object = document.get<picojson::object>();
        auto const it = object.find("id");
        if ((it == object.end()) || !it->second.is<std::string>() || it->second.get<std::string>().empty())
        {
            error.kind = DomainError::Kind::missing_id;
            error.message = path.string() + " has no id";
            return false;
        }

        auto const& value = it->second.get<std::string>();
        if (!is_uuid(value))
        {
            error.kind = DomainError::Kind::invalid_uuid;
            error.message = path.string() + " id is not a UUID";
            return false;
        }

        id = value;
        return true;
    }

    bool resolve_domain_identity(std::filesystem::path const& domain_path, std::optional<std::string> const& explicit_id, DomainIdentity& identity,
        DomainError& error)
    {
        identity = DomainIdentity{};
        auto file_id = std::optional<std::string>{};
        if (!read_domain_def_id(domain_path, file_id, error))
        {
            return false;
        }

        if (explicit_id && file_id && (*explicit_id != *file_id))
        {
            error.kind = DomainError::Kind::mismatch;
            error.message = "--domain-id " + *explicit_id + " does not match " + domain_def_path(domain_path).string() + " id " + *file_id;
            return false;
        }

        if (file_id)
        {
            identity.id = std::move(file_id);
            return true;
        }
        identity.id = explicit_id;
        return true;
    }
}
