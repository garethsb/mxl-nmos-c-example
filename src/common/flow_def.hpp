// SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
// SPDX-License-Identifier: Apache-2.0

#ifndef MXL_NMOS_EXAMPLE_FLOW_DEF_HPP
#define MXL_NMOS_EXAMPLE_FLOW_DEF_HPP

#include <optional>
#include <string>

#include "domain.hpp"

namespace mxl_nmos_example
{
inline constexpr char const* kVideoSenderName = "video";
inline constexpr char const* kAudioSenderName = "audio";
inline constexpr char const* kVideoReceiverName = "video";
inline constexpr char const* kAudioReceiverName = "audio";

// Fixed Sender flow identities (RFC 4122-shaped). Receiver flow ids come from IS-05.
inline constexpr char const* kVideoFlowId = "55555555-aaaa-4aaa-8aaa-555555555551";
inline constexpr char const* kAudioFlowId = "55555555-bbbb-4bbb-8bbb-555555555552";

inline constexpr char const* kGroupHintVideo = "mxl-nmos-c-example:video";
inline constexpr char const* kGroupHintAudio = "mxl-nmos-c-example:audio";

std::string video_sender_flow_def(DomainIdentity const& domain);
std::string audio_sender_flow_def(DomainIdentity const& domain);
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
