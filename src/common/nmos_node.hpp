// SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
// SPDX-License-Identifier: Apache-2.0

#ifndef MXL_NMOS_EXAMPLE_NMOS_NODE_HPP
#define MXL_NMOS_EXAMPLE_NMOS_NODE_HPP

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace mxl_nmos_example
{
    /**
     * Called by NvNmos when an IS-05 activation of a sender or receiver takes effect.
     * \param[in] name The sender or receiver name, from its urn:x-nvnmos:tag:name tag.
     * \param[in] transport_file The active transport file, or nullptr when the sender or receiver is disabled.
     * \return false to report that the activation failed.
     */
    using NmosActivationHandler = std::function<bool(char const* name, char const* transport_file)>;

    /** What NmosNode::start() needs to create the NMOS Node. */
    struct NmosNodeSettings
    {
        std::string label;                                 ///< The Node and Device label.
        std::string description;                           ///< The Node and Device description.
        std::string instance_id;                           ///< The instance id in the BCP-002-02 asset tags.
        std::string seed;                                  ///< NvNmos derives every resource id from this seed.
        std::string host_address;                          ///< The host address that the Node advertises for its APIs.
        unsigned int http_port = 0;                        ///< The port for the Node API and Connection API.
        std::vector<std::string> sender_transport_files;   ///< One MXL transport file per sender.
        std::vector<std::string> receiver_transport_files; ///< One MXL transport file per receiver.
        NmosActivationHandler on_sender_activated;         ///< Called when a sender activation takes effect.
        NmosActivationHandler on_receiver_activated;       ///< Called when a receiver activation takes effect.
    };

    /** An NMOS Node with MXL senders and receivers, run by NvNmos. */
    class NmosNode
    {
    public:
        NmosNode();
        NmosNode(NmosNode const&) = delete;
        NmosNode& operator=(NmosNode const&) = delete;

        /** Stop the Node if it is running. */
        ~NmosNode();

        /**
         * Create the Node and start its APIs.
         * \param[in] settings The Node settings. The handlers are copied, so settings need not outlive the call.
         * \return true on success.
         */
        bool start(NmosNodeSettings const& settings);

        /**
         * Report that the application has made a sender active without an IS-05 request, so that the Node API and Connection
         * API show it as active. The sender's activation handler is not called.
         * \param[in] name The sender name.
         * \param[in] transport_file The transport file to make active.
         * \return true on success.
         */
        bool activate_sender(char const* name, std::string const& transport_file);

        /** Stop the Node APIs and destroy the Node. After this, no handler is called. */
        void stop();

    private:
        struct Impl;
        std::unique_ptr<Impl> impl_;
    };

    /**
     * Make the MXL flow id for a sender. NvNmos derives it from the seed, so it is the same each time the producer starts.
     * \param[in] seed The Node seed.
     * \param[in] sender_name The sender name.
     * \return The flow id, or an empty string on failure.
     */
    std::string make_mxl_flow_id(std::string const& seed, char const* sender_name);
}

#endif
