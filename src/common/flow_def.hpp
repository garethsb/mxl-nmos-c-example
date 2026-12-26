// SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
// SPDX-License-Identifier: Apache-2.0

#ifndef MXL_NMOS_EXAMPLE_FLOW_DEF_HPP
#define MXL_NMOS_EXAMPLE_FLOW_DEF_HPP

#include <optional>
#include <string>
#include "domain.hpp"

namespace mxl_nmos_example
{
    /**
     * Sender and receiver names. Each transport file has its name in the urn:x-nvnmos:tag:name tag, and NvNmos passes the name to
     * the activation callback.
     */
    constexpr inline char const* kVideoSenderName = "video";
    constexpr inline char const* kAudioSenderName = "audio";
    constexpr inline char const* kVideoReceiverName = "video";
    constexpr inline char const* kAudioReceiverName = "audio";

    /**
     * The name passed to nmos_make_flow_id for a sender's MXL flow id, so that the MXL flow id differs from the IS-04 Flow id
     * of the same sender.
     * \param[in] sender_name The sender name.
     * \return The name to pass to nmos_make_flow_id.
     */
    inline std::string mxl_flow_id_seed_name(char const* sender_name)
    {
        return std::string(sender_name) + "-mxl";
    }

    /** Group hints, which tell an NMOS controller that the video and audio belong to the same group. */
    constexpr inline char const* kGroupHintVideo = "mxl-nmos-c-example:video";
    constexpr inline char const* kGroupHintAudio = "mxl-nmos-c-example:audio";

    /**
     * Build the video sender's transport file, which is also the MXL flow definition that the producer passes to
     * mxlCreateFlowWriter.
     * \param[in] domain The domain advertised in the urn:x-nvnmos:tag:mxl-domain-id tag.
     * \param[in] flow_id The MXL flow id.
     * \return The JSON text.
     */
    std::string video_sender_flow_def(DomainIdentity const& domain, std::string const& flow_id);

    /**
     * Build the audio sender's transport file, which is also the MXL flow definition that the producer passes to
     * mxlCreateFlowWriter.
     * \param[in] domain The domain advertised in the urn:x-nvnmos:tag:mxl-domain-id tag.
     * \param[in] flow_id The MXL flow id.
     * \return The JSON text.
     */
    std::string audio_sender_flow_def(DomainIdentity const& domain, std::string const& flow_id);

    /**
     * Build the video receiver's transport file. NvNmos derives the receiver's advertised capabilities from its format. The MXL flow
     * id comes from IS-05 activation instead.
     * \param[in] domain The domain advertised in the urn:x-nvnmos:tag:mxl-domain-id tag.
     * \return The JSON text.
     */
    std::string video_receiver_flow_def(DomainIdentity const& domain);

    /**
     * Build the audio receiver's transport file. NvNmos derives the receiver's advertised capabilities from its format. The MXL flow
     * id comes from IS-05 activation instead.
     * \param[in] domain The domain advertised in the urn:x-nvnmos:tag:mxl-domain-id tag.
     * \return The JSON text.
     */
    std::string audio_receiver_flow_def(DomainIdentity const& domain);

    /**
     * Get the MXL flow id from a transport file.
     * \param[in] json The transport file.
     * \return The top-level id, or empty if it is missing or not a UUID.
     */
    std::optional<std::string> flow_id_from_transport_file(std::string const& json);

    /**
     * Get the MXL domain id from a transport file.
     * \param[in] json The transport file.
     * \return The value of the urn:x-nvnmos:tag:mxl-domain-id tag, or empty if it is missing or empty.
     */
    std::optional<std::string> domain_id_from_transport_file(std::string const& json);

    /**
     * Get the value of the urn:x-nvnmos:tag:mxl-domain-id tag.
     * \param[in] domain The domain identity.
     * \return The domain id, or an empty string when the domain has no id.
     */
    std::string mxl_domain_id_tag(DomainIdentity const& domain);

    /**
     * Check that a transport file has the fields and tags that the MXL flow definition parser and libnvnmos need, without creating
     * an MXL instance or an NMOS Node.
     * \param[in] json The transport file.
     * \param[in] sender true to also require a flow id.
     * \param[in] video true for the video fields, false for the audio fields.
     * \param[out] error The first missing or invalid field.
     * \return true if the transport file is usable.
     */
    bool transport_file_is_usable(std::string const& json, bool sender, bool video, std::string& error);
}

#endif
