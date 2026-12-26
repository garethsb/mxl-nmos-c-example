// SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
// SPDX-License-Identifier: Apache-2.0

#include "flow_def.hpp"
#include <cstdint>
#include <optional>
#include "json.hpp"
#include "pattern.hpp"
#include "uuid.hpp"

namespace mxl_nmos_example
{
    namespace
    {
        picojson::value string_array(std::string const& value)
        {
            auto items = picojson::array{};
            items.emplace_back(value);
            return picojson::value{items};
        }

        picojson::value rational(std::int64_t numerator, std::int64_t denominator)
        {
            auto rate = picojson::object{};
            rate["numerator"] = picojson::value{numerator};
            rate["denominator"] = picojson::value{denominator};
            return picojson::value{rate};
        }

        picojson::object tags(char const* name, char const* group_hint, DomainIdentity const& domain)
        {
            auto object = picojson::object{};
            object["urn:x-nmos:tag:grouphint/v1.0"] = string_array(group_hint);
            object["urn:x-nvnmos:tag:name"] = string_array(name);
            object["urn:x-nvnmos:tag:mxl-domain-id"] = string_array(mxl_domain_id_tag(domain));
            return object;
        }

        picojson::value component(char const* name, std::int64_t width, std::int64_t height)
        {
            auto object = picojson::object{};
            object["name"] = picojson::value{std::string{name}};
            object["width"] = picojson::value{width};
            object["height"] = picojson::value{height};
            object["bit_depth"] = picojson::value{std::int64_t{10}};
            return picojson::value{object};
        }

        std::string serialize(picojson::object const& object)
        {
            return picojson::value{object}.serialize(true);
        }

        picojson::object video_body(char const* name, char const* group_hint, DomainIdentity const& domain)
        {
            auto object = picojson::object{};
            object["label"] = picojson::value{std::string{"1080p25 v210 colour bars"}};
            object["description"] = picojson::value{std::string{"1920x1080 progressive 25 fps v210"}};
            object["tags"] = picojson::value{tags(name, group_hint, domain)};
            object["format"] = picojson::value{std::string{"urn:x-nmos:format:video"}};
            object["media_type"] = picojson::value{std::string{"video/v210"}};
            object["grain_rate"] = rational(kGrainRateNumerator, kGrainRateDenominator);
            object["frame_width"] = picojson::value{std::int64_t{kVideoWidth}};
            object["frame_height"] = picojson::value{std::int64_t{kVideoHeight}};
            object["interlace_mode"] = picojson::value{std::string{"progressive"}};
            object["colorspace"] = picojson::value{std::string{"BT709"}};
            object["transfer_characteristic"] = picojson::value{std::string{"SDR"}};
            auto components = picojson::array{};
            components.push_back(component("Y", kVideoWidth, kVideoHeight));
            components.push_back(component("Cb", kVideoWidth / 2, kVideoHeight));
            components.push_back(component("Cr", kVideoWidth / 2, kVideoHeight));
            object["components"] = picojson::value{components};
            return object;
        }

        picojson::object audio_body(char const* name, char const* group_hint, DomainIdentity const& domain)
        {
            auto object = picojson::object{};
            object["label"] = picojson::value{std::string{"stereo 48 kHz float32"}};
            object["description"] = picojson::value{std::string{"2 ch, 48 kHz, 32 bit"}};
            object["tags"] = picojson::value{tags(name, group_hint, domain)};
            object["format"] = picojson::value{std::string{"urn:x-nmos:format:audio"}};
            object["media_type"] = picojson::value{std::string{"audio/float32"}};
            object["sample_rate"] = rational(kAudioSampleRate, 1);
            object["channel_count"] = picojson::value{std::int64_t{kAudioChannels}};
            object["bit_depth"] = picojson::value{std::int64_t{32}};
            return object;
        }

        bool require_string(picojson::object const& object, char const* key, std::string& error)
        {
            auto const it = object.find(key);
            if ((it == object.end()) || !it->second.is<std::string>() || it->second.get<std::string>().empty())
            {
                error = std::string("missing or empty ") + key;
                return false;
            }
            return true;
        }

        bool require_tag_array(picojson::object const& tags_object, char const* key, std::string& error)
        {
            auto const it = tags_object.find(key);
            if ((it == tags_object.end()) || !it->second.is<picojson::array>() || it->second.get<picojson::array>().empty())
            {
                error = std::string("missing tag ") + key;
                return false;
            }
            if (!it->second.get<picojson::array>().front().is<std::string>())
            {
                error = std::string("tag ") + key + " is not a string array";
                return false;
            }
            return true;
        }

        bool require_rational(picojson::object const& object, char const* key, std::string& error)
        {
            auto const it = object.find(key);
            if ((it == object.end()) || !it->second.is<picojson::object>())
            {
                error = std::string("missing ") + key;
                return false;
            }
            auto const& rate = it->second.get<picojson::object>();
            if (rate.find("numerator") == rate.end())
            {
                error = std::string(key) + " has no numerator";
                return false;
            }
            return true;
        }
    }

    std::string mxl_domain_id_tag(DomainIdentity const& domain)
    {
        return domain.id.value_or("");
    }

    std::string video_sender_flow_def(DomainIdentity const& domain, std::string const& flow_id)
    {
        auto object = video_body(kVideoSenderName, kGroupHintVideo, domain);
        object["id"] = picojson::value{flow_id};
        return serialize(object);
    }

    std::string audio_sender_flow_def(DomainIdentity const& domain, std::string const& flow_id)
    {
        auto object = audio_body(kAudioSenderName, kGroupHintAudio, domain);
        object["id"] = picojson::value{flow_id};
        return serialize(object);
    }

    std::string video_receiver_flow_def(DomainIdentity const& domain)
    {
        return serialize(video_body(kVideoReceiverName, kGroupHintVideo, domain));
    }

    std::string audio_receiver_flow_def(DomainIdentity const& domain)
    {
        return serialize(audio_body(kAudioReceiverName, kGroupHintAudio, domain));
    }

    std::optional<std::string> flow_id_from_transport_file(std::string const& json)
    {
        auto document = picojson::value{};
        if (!picojson::parse(document, json).empty() || !document.is<picojson::object>())
        {
            return std::nullopt;
        }
        auto const& object = document.get<picojson::object>();
        auto const it = object.find("id");
        if ((it == object.end()) || !it->second.is<std::string>())
        {
            return std::nullopt;
        }
        auto const& id = it->second.get<std::string>();
        if (!is_uuid(id))
        {
            return std::nullopt;
        }
        return id;
    }

    std::optional<std::string> domain_id_from_transport_file(std::string const& json)
    {
        auto document = picojson::value{};
        if (!picojson::parse(document, json).empty() || !document.is<picojson::object>())
        {
            return std::nullopt;
        }
        auto const& tags_value = document.get("tags");
        if (!tags_value.is<picojson::object>())
        {
            return std::nullopt;
        }
        auto const& ids = tags_value.get("urn:x-nvnmos:tag:mxl-domain-id");
        if (!ids.is<picojson::array>() || !ids.get(0).is<std::string>() || ids.get(0).get<std::string>().empty())
        {
            return std::nullopt;
        }
        return ids.get(0).get<std::string>();
    }

    bool transport_file_is_usable(std::string const& json, bool sender, bool video, std::string& error)
    {
        auto document = picojson::value{};
        auto const parse_error = picojson::parse(document, json);
        if (!parse_error.empty())
        {
            error = parse_error;
            return false;
        }
        if (!document.is<picojson::object>())
        {
            error = "root is not a JSON object";
            return false;
        }
        auto const& object = document.get<picojson::object>();

        if (sender)
        {
            auto const it = object.find("id");
            if ((it == object.end()) || !it->second.is<std::string>() || !is_uuid(it->second.get<std::string>()))
            {
                error = "sender flow id is missing or not a UUID";
                return false;
            }
        }

        if (!require_string(object, "label", error) || !require_string(object, "format", error) || !require_string(object, "media_type", error))
        {
            return false;
        }

        auto const tags_it = object.find("tags");
        if ((tags_it == object.end()) || !tags_it->second.is<picojson::object>())
        {
            error = "missing tags";
            return false;
        }
        auto const& tags_object = tags_it->second.get<picojson::object>();
        if (!require_tag_array(tags_object, "urn:x-nmos:tag:grouphint/v1.0", error) ||
            !require_tag_array(tags_object, "urn:x-nvnmos:tag:name", error) ||
            !require_tag_array(tags_object, "urn:x-nvnmos:tag:mxl-domain-id", error))
        {
            return false;
        }

        auto const& group = tags_object.at("urn:x-nmos:tag:grouphint/v1.0").get<picojson::array>().front().get<std::string>();
        if (group.find(':') == std::string::npos)
        {
            error = "group hint must be <group>:<role>";
            return false;
        }

        if (video)
        {
            if (!require_rational(object, "grain_rate", error))
            {
                return false;
            }
            if ((object.find("frame_width") == object.end()) || (object.find("frame_height") == object.end()))
            {
                error = "video flow is missing frame size";
                return false;
            }
            if ((object.find("components") == object.end()) || !object.at("components").is<picojson::array>() ||
                (object.at("components").get<picojson::array>().size() < 3))
            {
                error = "video flow is missing components";
                return false;
            }
        }
        else if (!require_rational(object, "sample_rate", error))
        {
            return false;
        }

        error.clear();
        return true;
    }
}
