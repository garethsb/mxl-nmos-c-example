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
    using NmosActivationHandler = std::function<bool(char const* name, char const* transport_file)>;

    struct NmosNodeSettings
    {
        std::string label;
        std::string description;
        std::string instance_id;
        std::string seed;
        std::string host_address;
        unsigned int http_port = 0;
        std::vector<std::string> sender_transport_files;
        std::vector<std::string> receiver_transport_files;
        NmosActivationHandler on_sender_activated;
        NmosActivationHandler on_receiver_activated;
    };

    class NmosNode
    {
    public:
        NmosNode();
        NmosNode(NmosNode const&) = delete;
        NmosNode& operator=(NmosNode const&) = delete;
        ~NmosNode();

        bool start(NmosNodeSettings const& settings);
        bool activate_sender(char const* name, std::string const& transport_file);
        void stop();

    private:
        struct Impl;
        std::unique_ptr<Impl> impl_;
    };

    std::string make_mxl_flow_id(std::string const& seed, char const* sender_name);
}

#endif
