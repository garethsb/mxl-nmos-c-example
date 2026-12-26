// SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
// SPDX-License-Identifier: Apache-2.0

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>
#include <unistd.h>
#include "common/domain.hpp"
#include "common/flow_def.hpp"
#include "common/json.hpp"
#include "common/options.hpp"
#include "common/uuid.hpp"

namespace
{
    namespace fs = std::filesystem;
    using mxl_nmos_example::DomainError;
    using mxl_nmos_example::DomainIdentity;
    using mxl_nmos_example::kDomainDefFileName;
    using mxl_nmos_example::ParseResult;

    auto failures = 0;

    void expect(bool condition, char const* expression)
    {
        if (!condition)
        {
            std::cerr << "FAIL: " << expression << '\n';
            ++failures;
        }
    }

#define EXPECT(condition) expect(static_cast<bool>(condition), #condition)

    class TempDir
    {
    public:
        TempDir()
        {
            auto template_path = (fs::temp_directory_path() / "mxl-nmos-XXXXXX").string();
            auto buffer = std::vector<char>(template_path.begin(), template_path.end());
            buffer.push_back('\0');
            if (mkdtemp(buffer.data()) == nullptr)
            {
                throw std::runtime_error("mkdtemp failed");
            }
            path_ = buffer.data();
        }

        TempDir(TempDir const&) = delete;
        TempDir& operator=(TempDir const&) = delete;

        ~TempDir()
        {
            auto ec = std::error_code{};
            fs::remove_all(path_, ec);
        }

        fs::path const& path() const
        {
            return path_;
        }

        void write_domain_def(std::string const& body) const
        {
            auto file = std::ofstream{path_ / kDomainDefFileName};
            file << body;
        }

    private:
        fs::path path_;
    };

    std::string domain_tag(std::string const& json)
    {
        auto document = picojson::value{};
        auto const err = picojson::parse(document, json);
        if (!err.empty() || !document.is<picojson::object>())
        {
            return "<unparseable>";
        }
        auto const& tags = document.get<picojson::object>().at("tags").get<picojson::object>();
        return tags.at("urn:x-nvnmos:tag:mxl-domain-id").get<picojson::array>().front().get<std::string>();
    }

    constexpr char const* kUuidA = "11111111-1111-4111-8111-111111111111";
    constexpr char const* kUuidB = "22222222-2222-4222-8222-222222222222";

    void test_uuid()
    {
        EXPECT(mxl_nmos_example::is_uuid(kUuidA));
        EXPECT(!mxl_nmos_example::is_uuid("not-a-uuid"));
        EXPECT(!mxl_nmos_example::is_uuid(""));
        EXPECT(!mxl_nmos_example::is_uuid("11111111111141118111111111111111"));
        EXPECT(!mxl_nmos_example::is_uuid("11111111-1111-4111-8111-11111111111A"));
    }

    void test_no_file()
    {
        auto const dir = TempDir{};
        DomainIdentity identity;
        DomainError error;
        EXPECT(mxl_nmos_example::resolve_domain_identity(dir.path(), std::nullopt, identity, error));
        EXPECT(!identity.id.has_value());
        EXPECT(error.kind == DomainError::Kind::none);

        EXPECT(mxl_nmos_example::resolve_domain_identity(dir.path(), std::string{kUuidA}, identity, error));
        EXPECT(identity.id == kUuidA);
    }

    void test_valid_file()
    {
        auto const dir = TempDir{};
        dir.write_domain_def(std::string{"{\"id\":\""} + kUuidA + "\",\"label\":\"test\"}");
        DomainIdentity identity;
        DomainError error;
        EXPECT(mxl_nmos_example::resolve_domain_identity(dir.path(), std::nullopt, identity, error));
        EXPECT(identity.id == kUuidA);

        EXPECT(mxl_nmos_example::resolve_domain_identity(dir.path(), std::string{kUuidA}, identity, error));
        EXPECT(identity.id == kUuidA);
    }

    void test_malformed_file()
    {
        auto const dir = TempDir{};
        dir.write_domain_def("{ not json");
        DomainIdentity identity;
        DomainError error;
        EXPECT(!mxl_nmos_example::resolve_domain_identity(dir.path(), std::nullopt, identity, error));
        EXPECT(error.kind == DomainError::Kind::parse);
    }

    void test_missing_id()
    {
        auto const dir = TempDir{};
        dir.write_domain_def("{\"label\":\"no id\"}");
        DomainIdentity identity;
        DomainError error;
        EXPECT(!mxl_nmos_example::resolve_domain_identity(dir.path(), std::nullopt, identity, error));
        EXPECT(error.kind == DomainError::Kind::missing_id);

        dir.write_domain_def("{\"id\":\"\"}");
        EXPECT(!mxl_nmos_example::resolve_domain_identity(dir.path(), std::nullopt, identity, error));
        EXPECT(error.kind == DomainError::Kind::missing_id);
    }

    void test_invalid_uuid()
    {
        auto const dir = TempDir{};
        dir.write_domain_def("{\"id\":\"not-a-uuid\"}");
        DomainIdentity identity;
        DomainError error;
        EXPECT(!mxl_nmos_example::resolve_domain_identity(dir.path(), std::nullopt, identity, error));
        EXPECT(error.kind == DomainError::Kind::invalid_uuid);
    }

    void test_mismatch()
    {
        auto const dir = TempDir{};
        dir.write_domain_def(std::string{"{\"id\":\""} + kUuidA + "\"}");
        DomainIdentity identity;
        DomainError error;
        EXPECT(!mxl_nmos_example::resolve_domain_identity(dir.path(), std::string{kUuidB}, identity, error));
        EXPECT(error.kind == DomainError::Kind::mismatch);
    }

    void test_transport_files()
    {
        DomainIdentity none;
        DomainIdentity concrete;
        concrete.id = kUuidA;

        auto error = std::string{};
        auto const video_null = mxl_nmos_example::video_sender_flow_def(none, kUuidA);
        auto const audio_null = mxl_nmos_example::audio_sender_flow_def(none, kUuidB);
        auto const video_id = mxl_nmos_example::video_sender_flow_def(concrete, kUuidA);
        auto const audio_id = mxl_nmos_example::audio_sender_flow_def(concrete, kUuidB);
        auto const video_rx = mxl_nmos_example::video_receiver_flow_def(none);
        auto const audio_rx = mxl_nmos_example::audio_receiver_flow_def(concrete);

        EXPECT(mxl_nmos_example::transport_file_is_usable(video_null, true, true, error));
        EXPECT(mxl_nmos_example::transport_file_is_usable(audio_null, true, false, error));
        EXPECT(mxl_nmos_example::transport_file_is_usable(video_id, true, true, error));
        EXPECT(mxl_nmos_example::transport_file_is_usable(audio_id, true, false, error));
        EXPECT(mxl_nmos_example::transport_file_is_usable(video_rx, false, true, error));
        EXPECT(mxl_nmos_example::transport_file_is_usable(audio_rx, false, false, error));

        EXPECT(domain_tag(video_null).empty());
        EXPECT(domain_tag(audio_null).empty());
        EXPECT(domain_tag(video_id) == kUuidA);
        EXPECT(domain_tag(audio_id) == kUuidA);
        EXPECT(domain_tag(video_rx).empty());
        EXPECT(domain_tag(audio_rx) == kUuidA);

        auto video_doc = picojson::value{};
        EXPECT(picojson::parse(video_doc, video_null).empty());
        EXPECT(video_doc.get<picojson::object>().at("id").get<std::string>() == kUuidA);
        EXPECT(video_doc.get<picojson::object>().count("id") == 1);

        auto rx_doc = picojson::value{};
        EXPECT(picojson::parse(rx_doc, video_rx).empty());
        EXPECT(rx_doc.get<picojson::object>().count("id") == 0);
        auto const parsed_id = mxl_nmos_example::flow_id_from_transport_file(video_null);
        EXPECT(parsed_id.has_value() && (*parsed_id == kUuidA));
        EXPECT(!mxl_nmos_example::flow_id_from_transport_file(video_rx).has_value());

        EXPECT(mxl_nmos_example::domain_id_from_transport_file(video_id) == kUuidA);
        EXPECT(!mxl_nmos_example::domain_id_from_transport_file(video_null).has_value());
        EXPECT(!mxl_nmos_example::domain_id_from_transport_file("{}").has_value());
        EXPECT(!mxl_nmos_example::domain_id_from_transport_file("[]").has_value());
        EXPECT(!mxl_nmos_example::domain_id_from_transport_file("not json").has_value());
    }

    void test_options()
    {
        auto options = mxl_nmos_example::Options{};
        auto error = std::string{};
        char help[] = "prog";
        char help_flag[] = "--help";
        char* help_argv[] = {help, help_flag};
        EXPECT(mxl_nmos_example::parse_options(2, help_argv, options, error) == ParseResult::help);

        char version_flag[] = "--version";
        char* version_argv[] = {help, version_flag};
        EXPECT(mxl_nmos_example::parse_options(2, version_argv, options, error) == ParseResult::version);

        char domain_flag[] = "--domain";
        char domain_path[] = "/tmp/example-domain";
        char* ok_argv[] = {help, domain_flag, domain_path};
        EXPECT(mxl_nmos_example::parse_options(3, ok_argv, options, error) == ParseResult::ok);
        EXPECT(options.domain_path == domain_path);

        char* missing_argv[] = {help};
        EXPECT(mxl_nmos_example::parse_options(1, missing_argv, options, error) == ParseResult::error);

        char id_flag[] = "--domain-id";
        char bad_id[] = "nope";
        char* bad_id_argv[] = {help, domain_flag, domain_path, id_flag, bad_id};
        EXPECT(mxl_nmos_example::parse_options(5, bad_id_argv, options, error) == ParseResult::error);
    }
}

int main()
{
    try
    {
        test_uuid();
        test_no_file();
        test_valid_file();
        test_malformed_file();
        test_missing_id();
        test_invalid_uuid();
        test_mismatch();
        test_transport_files();
        test_options();
    }
    catch (std::exception const& ex)
    {
        std::cerr << "exception: " << ex.what() << '\n';
        return EXIT_FAILURE;
    }

    if (failures != 0)
    {
        std::cerr << failures << " assertion(s) failed\n";
        return EXIT_FAILURE;
    }
    std::cout << "domain and flow definition tests passed\n";
    return EXIT_SUCCESS;
}
