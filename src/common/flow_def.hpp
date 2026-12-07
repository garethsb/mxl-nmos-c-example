// SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
// SPDX-License-Identifier: Apache-2.0

#ifndef MXL_NMOS_EXAMPLE_FLOW_DEF_HPP
#define MXL_NMOS_EXAMPLE_FLOW_DEF_HPP

#include <optional>
#include <string>
#include "domain.hpp"

namespace mxl_nmos_example
{
    // Sender names used in transport-file tags and NvNmos config.
    constexpr inline char const* kVideoSenderName = "video";
    constexpr inline char const* kAudioSenderName = "audio";
    constexpr inline char const* kVideoReceiverName = "video";
    constexpr inline char const* kAudioReceiverName = "audio";

    // Name passed to nmos_make_flow_id so the MXL flow UUID is not the IS-04
    // Flow id for the same sender.
    inline std::string mxl_flow_id_seed_name(char const* sender_name)
    {
        return std::string(sender_name) + "-mxl";
    }

    constexpr inline char const* kGroupHintVideo = "mxl-nmos-c-example:video";
    constexpr inline char const* kGroupHintAudio = "mxl-nmos-c-example:audio";

    std::string video_sender_flow_def(DomainIdentity const& domain, std::string const& flow_id);
    std::string audio_sender_flow_def(DomainIdentity const& domain, std::string const& flow_id);
    std::string video_receiver_flow_def(DomainIdentity const& domain);
    std::string audio_receiver_flow_def(DomainIdentity const& domain);

    // Top-level flow id from an MXL transport file, if present and a UUID.
    std::optional<std::string> flow_id_from_transport_file(std::string const& json);

    // JSON tag value advertised as urn:x-nvnmos:tag:mxl-domain-id.
    std::string mxl_domain_id_tag(DomainIdentity const& domain);

    // Fields and NvNmos tags required by the MXL flow definition parser and by
    // libnvnmos. Does not construct an MXL instance or an NMOS Node.
    bool transport_file_is_usable(std::string const& json, bool sender, bool video, std::string& error);
}

#endif
