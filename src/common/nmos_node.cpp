// SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
// SPDX-License-Identifier: Apache-2.0

#include "nmos_node.hpp"
#include <iostream>
#include <sstream>
#include <nvnmos.h>
#include "flow_def.hpp"

namespace mxl_nmos_example
{
    namespace
    {
        void handle_log(NvNmosNodeServer*, char const* categories, int level, char const* message)
        {
            auto line = std::ostringstream{};
            line << message << " [" << level << ':' << (categories ? categories : "") << "]\n";
            std::cerr << line.str();
        }
    }

    struct NmosNode::Impl
    {
        static bool handle_connection_activated(NvNmosNodeServer* server, NvNmosSide side, char const* name, char const* transport_file)
        {
            auto const* impl = static_cast<Impl const*>(server->user_data);
            auto const& handler = (side == NVNMOS_SIDE_SENDER) ? impl->on_sender_activated : impl->on_receiver_activated;
            return !handler || handler(name, transport_file);
        }

        NvNmosNodeServer server{};
        NmosActivationHandler on_sender_activated;
        NmosActivationHandler on_receiver_activated;
        bool started = false;
    };

    NmosNode::NmosNode()
        : impl_{std::make_unique<Impl>()}
    {}

    NmosNode::~NmosNode()
    {
        stop();
    }

    bool NmosNode::start(NmosNodeSettings const& settings)
    {
        impl_->on_sender_activated = settings.on_sender_activated;
        impl_->on_receiver_activated = settings.on_receiver_activated;

        char const* host_addresses[] = {settings.host_address.c_str()};
        char const* functions[] = {"MXL example"};
        auto asset = NvNmosAssetConfig{};
        asset.manufacturer = "NVIDIA";
        asset.product = "mxl-nmos-c-example";
        asset.instance_id = settings.instance_id.c_str();
        asset.functions = functions;
        asset.num_functions = 1;

        auto senders = std::vector<NvNmosSenderConfig>(settings.sender_transport_files.size());
        for (auto i = std::size_t{0}; i < senders.size(); ++i)
        {
            senders[i].transport = NVNMOS_TRANSPORT_MXL;
            senders[i].transport_file = settings.sender_transport_files[i].c_str();
        }
        auto receivers = std::vector<NvNmosReceiverConfig>(settings.receiver_transport_files.size());
        for (auto i = std::size_t{0}; i < receivers.size(); ++i)
        {
            receivers[i].transport = NVNMOS_TRANSPORT_MXL;
            receivers[i].transport_file = settings.receiver_transport_files[i].c_str();
        }

        auto node = NvNmosNodeConfig{};
        node.host_addresses = host_addresses;
        node.num_host_addresses = 1;
        node.http_port = settings.http_port;
        node.label = settings.label.c_str();
        node.description = settings.description.c_str();
        node.asset_tags = &asset;
        node.seed = settings.seed.c_str();
        node.senders = senders.data();
        node.num_senders = static_cast<unsigned int>(senders.size());
        node.receivers = receivers.data();
        node.num_receivers = static_cast<unsigned int>(receivers.size());
        node.connection_activated = &Impl::handle_connection_activated;
        node.log_callback = &handle_log;
        node.log_level = NVNMOS_LOG_WARNING;

        impl_->server.user_data = impl_.get();
        impl_->started = create_nmos_node_server(&node, &impl_->server);
        return impl_->started;
    }

    bool NmosNode::activate_sender(char const* name, std::string const& transport_file)
    {
        return nmos_connection_activate(&impl_->server, NVNMOS_SIDE_SENDER, name, transport_file.c_str());
    }

    void NmosNode::stop()
    {
        if (impl_->started)
        {
            destroy_nmos_node_server(&impl_->server);
            impl_->started = false;
        }
    }

    std::string make_mxl_flow_id(std::string const& seed, char const* sender_name)
    {
        char id[NVNMOS_ID_LEN]{};
        auto const name = mxl_flow_id_seed_name(sender_name);
        if (!nmos_make_flow_id(seed.c_str(), name.c_str(), id, sizeof id))
        {
            return {};
        }
        return id;
    }
}
