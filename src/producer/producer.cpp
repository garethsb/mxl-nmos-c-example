// SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
// SPDX-License-Identifier: Apache-2.0

#include "producer.hpp"
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <string>
#include <string_view>
#include <mxl/mxl.h>
#include "common/flow_def.hpp"
#include "common/nmos_node.hpp"
#include "common/shutdown.hpp"
#include "flow_writer.hpp"

namespace mxl_nmos_example
{
    int run_producer(Options const& options, DomainIdentity const& identity)
    {
        auto ec = std::error_code{};
        std::filesystem::create_directories(options.domain_path, ec);

        auto is_tmpfs = false;
        if ((mxlIsTmpFs(options.domain_path.c_str(), &is_tmpfs) != MXL_STATUS_OK) || !is_tmpfs)
        {
            std::cerr << "MXL domain path must be on tmpfs (typically under /dev/shm)\n";
            return EXIT_FAILURE;
        }

        auto const seed = std::string{"mxl-nmos-producer:"} + std::to_string(options.http_port);
        auto const video_flow_id = make_mxl_flow_id(seed, kVideoSenderName);
        auto const audio_flow_id = make_mxl_flow_id(seed, kAudioSenderName);
        if (video_flow_id.empty() || audio_flow_id.empty())
        {
            std::cerr << "failed to compute MXL flow ids\n";
            return EXIT_FAILURE;
        }
        auto const video_flow_def = video_sender_flow_def(identity, video_flow_id);
        auto const audio_flow_def = audio_sender_flow_def(identity, audio_flow_id);

        auto const instance = mxlCreateInstance(options.domain_path.c_str(), "{}");
        if (instance == nullptr)
        {
            std::cerr << "failed to create MXL instance\n";
            return EXIT_FAILURE;
        }
        auto video_writer = FlowWriterThread{instance, video_flow_def, true};
        auto audio_writer = FlowWriterThread{instance, audio_flow_def, false};

        auto settings = NmosNodeSettings{};
        settings.label = "mxl-nmos-producer";
        settings.description = "MXL test-pattern producer";
        settings.instance_id = "producer";
        settings.seed = seed;
        settings.host_address = options.host_address;
        settings.http_port = options.http_port;
        settings.sender_transport_files = {video_flow_def, audio_flow_def};
        settings.on_sender_activated = [&](char const* name, char const* transport_file)
        {
            auto const sender = std::string_view{(name != nullptr) ? name : ""};
            FlowWriterThread* writer = nullptr;
            if (sender == kVideoSenderName)
            {
                writer = &video_writer;
            }
            else if (sender == kAudioSenderName)
            {
                writer = &audio_writer;
            }
            else
            {
                std::cerr << "unknown sender " << sender << '\n';
                return false;
            }
            if (transport_file != nullptr)
            {
                writer->start();
            }
            else
            {
                writer->stop();
            }
            std::cout << sender << ((transport_file != nullptr) ? " sender enabled" : " sender disabled") << '\n';
            std::cout.flush();
            return true;
        };

        auto node = NmosNode{};
        if (!node.start(settings))
        {
            std::cerr << "failed to create NvNmos Node server\n";
            mxlDestroyInstance(instance);
            return EXIT_FAILURE;
        }

        video_writer.start();
        audio_writer.start();
        if (!node.activate_sender(kVideoSenderName, video_flow_def) || !node.activate_sender(kAudioSenderName, audio_flow_def))
        {
            std::cerr << "failed to report sender activation\n";
            node.stop();
            video_writer.stop();
            audio_writer.stop();
            mxlDestroyInstance(instance);
            return EXIT_FAILURE;
        }

        install_shutdown_handlers();

        std::cout << "listening on http://" << options.host_address << ':' << options.http_port << '\n';
        std::cout << "seed " << seed << '\n';
        std::cout << "video sender flow id " << video_flow_id << '\n';
        std::cout << "audio sender flow id " << audio_flow_id << '\n';
        std::cout.flush();

        wait_for_shutdown();

        node.stop();
        video_writer.stop();
        audio_writer.stop();
        mxlDestroyInstance(instance);
        return EXIT_SUCCESS;
    }
}
