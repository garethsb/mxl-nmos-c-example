// SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
// SPDX-License-Identifier: Apache-2.0

#include "consumer.hpp"
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <mxl/mxl.h>
#include "common/flow_def.hpp"
#include "common/nmos_node.hpp"
#include "common/shutdown.hpp"
#include "flow_reader.hpp"

namespace mxl_nmos_example
{
    int run_consumer(Options const& options, DomainIdentity const& identity)
    {
        auto ec = std::error_code{};
        std::filesystem::create_directories(options.domain_path, ec);

        // MXL flows are shared memory files, so the domain directory must be on tmpfs.
        auto is_tmpfs = false;
        if ((mxlIsTmpFs(options.domain_path.c_str(), &is_tmpfs) != MXL_STATUS_OK) || !is_tmpfs)
        {
            std::cerr << "MXL domain path must be on tmpfs (typically under /dev/shm)\n";
            return EXIT_FAILURE;
        }

        auto const instance = std::unique_ptr<mxlInstance_t, decltype(&mxlDestroyInstance)>{
            mxlCreateInstance(options.domain_path.c_str(), "{}"), &mxlDestroyInstance};
        if (instance == nullptr)
        {
            std::cerr << "failed to create MXL instance\n";
            return EXIT_FAILURE;
        }
        auto video_reader = FlowReaderThread{instance.get(), true};
        auto audio_reader = FlowReaderThread{instance.get(), false};

        auto const seed = std::string{"mxl-nmos-consumer:"} + std::to_string(options.http_port);
        auto settings = NmosNodeSettings{};
        settings.label = "mxl-nmos-consumer";
        settings.description = "MXL consumer";
        settings.instance_id = "consumer";
        settings.seed = seed;
        settings.host_address = options.host_address;
        settings.http_port = options.http_port;
        settings.receiver_transport_files = {video_receiver_flow_def(identity), audio_receiver_flow_def(identity)};
        // When a controller connects a receiver through IS-05, read the MXL flow named by the id in the transport file.
        // When it disables the receiver, stop reading.
        settings.on_receiver_activated = [&](char const* name, char const* transport_file)
        {
            auto const receiver = std::string_view{(name != nullptr) ? name : ""};
            FlowReaderThread* reader = nullptr;
            if (receiver == kVideoReceiverName)
            {
                reader = &video_reader;
            }
            else if (receiver == kAudioReceiverName)
            {
                reader = &audio_reader;
            }
            else
            {
                std::cerr << "unknown receiver " << receiver << '\n';
                return false;
            }
            auto flow_id = std::optional<std::string>{};
            if (transport_file != nullptr)
            {
                flow_id = flow_id_from_transport_file(transport_file);
                if (!flow_id)
                {
                    // Enable without a flow identity is a deactivation, not an error.
                    std::cout << receiver << " enabled without a flow id; stopping reader\n";
                    std::cout.flush();
                }
                // The consumer reads only its own domain, so a flow in another domain looks like a missing flow.
                auto const domain_id = domain_id_from_transport_file(transport_file);
                if (domain_id && (domain_id != identity.id))
                {
                    std::cerr << receiver << " activated for MXL domain " << *domain_id << ", but the domain id of this consumer is "
                              << identity.id.value_or("not known") << '\n';
                }
            }
            if (flow_id)
            {
                reader->start(*flow_id);
            }
            else
            {
                reader->stop();
            }
            return true;
        };

        auto node = NmosNode{};
        if (!node.start(settings))
        {
            std::cerr << "failed to create NvNmos Node server\n";
            return EXIT_FAILURE;
        }

        install_shutdown_handlers();

        std::cout << "listening on http://" << options.host_address << ':' << options.http_port << '\n';
        std::cout << "seed " << seed << '\n';
        std::cout << "waiting for IS-05 activation\n";
        std::cout.flush();

        // The objects are destroyed in reverse order of declaration. The Node stops first, so no activation handler runs while
        // the threads stop. The MXL instance is destroyed last.
        return wait_for_shutdown();
    }
}
