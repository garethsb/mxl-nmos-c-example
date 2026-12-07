// SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
// SPDX-License-Identifier: Apache-2.0

#include "producer.hpp"
#include <csignal>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <algorithm>
#include <atomic>
#include <filesystem>
#include <iostream>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include <nvnmos.h>
#include <mxl/flow.h>
#include <mxl/mxl.h>
#include <mxl/time.h>
#include "common/flow_def.hpp"
#include "common/pattern.hpp"

namespace mxl_nmos_example
{
    namespace
    {
        std::atomic<bool> g_interrupt{false};

        void on_signal(int)
        {
            g_interrupt.store(true);
        }

        void handle_log(NvNmosNodeServer*, char const* categories, int level, char const* message)
        {
            std::cerr << message << " [" << level << ':' << (categories ? categories : "") << "]\n";
        }

        void copy_floats_to_channel(mxlMutableWrappedMultiBufferSlice const& slices, std::size_t channel, float const* samples,
            std::size_t sample_count)
        {
            auto written = std::size_t{0};
            for (auto fragment = 0; (fragment < 2) && (written < sample_count); ++fragment)
            {
                auto const& part = slices.base.fragments[fragment];
                if ((part.pointer == nullptr) || (part.size == 0))
                {
                    continue;
                }
                auto* destination = static_cast<std::uint8_t*>(part.pointer) + (channel * slices.stride);
                auto const floats = part.size / sizeof(float);
                auto const n = std::min(floats, sample_count - written);
                std::memcpy(destination, samples + written, n * sizeof(float));
                written += n;
            }
        }

        struct SenderWorker
        {
            std::string name;
            std::string flow_def;
            bool video = false;
            std::mutex mutex;
            bool want_active = false;
            std::atomic<bool> stop{true};
            std::thread thread;
        };

        struct ProducerSession
        {
            mxlInstance instance{};
            NvNmosNodeServer server{};
            SenderWorker video;
            SenderWorker audio;

            SenderWorker* worker_for(char const* name)
            {
                if (name == nullptr)
                {
                    return nullptr;
                }
                if (video.name == name)
                {
                    return &video;
                }
                if (audio.name == name)
                {
                    return &audio;
                }
                return nullptr;
            }
        };

        void stop_worker(SenderWorker& worker)
        {
            worker.stop.store(true);
            if (worker.thread.joinable())
            {
                worker.thread.join();
            }
        }

        void video_loop(ProducerSession const* session, SenderWorker const* worker)
        {
            mxlFlowWriter writer = nullptr;
            auto config = mxlFlowConfigInfo{};
            auto created = false;
            if (mxlCreateFlowWriter(session->instance, worker->flow_def.c_str(), "{}", &writer, &config, &created) != MXL_STATUS_OK)
            {
                std::cerr << "failed to create video flow writer\n";
                return;
            }
            auto const rate = config.common.grainRate;
            while (!worker->stop.load())
            {
                auto const index = mxlGetCurrentIndex(&rate);
                if (index == MXL_UNDEFINED_INDEX)
                {
                    mxlSleepForNs(1'000'000);
                    continue;
                }
                auto grain = mxlGrainInfo{};
                std::uint8_t* buffer = nullptr;
                auto const status = mxlFlowWriterOpenGrain(writer, index, &grain, &buffer);
                if (status != MXL_STATUS_OK)
                {
                    mxlSleepForNs(1'000'000);
                    continue;
                }
                fill_v210_colour_bars(
                    buffer, grain.grainSize, kVideoWidth, kVideoHeight, static_cast<int>(index % static_cast<std::uint64_t>(kVideoWidth)));
                grain.validSlices = grain.totalSlices;
                if (mxlFlowWriterCommitGrain(writer, &grain) != MXL_STATUS_OK)
                {
                    mxlFlowWriterCancelGrain(writer);
                }
                auto const wait_ns = mxlGetNsUntilIndex(index + 1, &rate);
                if ((wait_ns != MXL_UNDEFINED_INDEX) && (wait_ns > 0))
                {
                    mxlSleepForNs(wait_ns);
                }
            }
            mxlReleaseFlowWriter(session->instance, writer);
        }

        void audio_loop(ProducerSession const* session, SenderWorker const* worker)
        {
            mxlFlowWriter writer = nullptr;
            auto config = mxlFlowConfigInfo{};
            auto created = false;
            if (mxlCreateFlowWriter(session->instance, worker->flow_def.c_str(), "{}", &writer, &config, &created) != MXL_STATUS_OK)
            {
                std::cerr << "failed to create audio flow writer\n";
                return;
            }
            auto const rate = config.common.grainRate;
            auto const batch = static_cast<std::size_t>(kAudioBatchSamples);
            auto samples = std::vector<float>(batch);
            while (!worker->stop.load())
            {
                auto const index = mxlGetCurrentIndex(&rate);
                if (index == MXL_UNDEFINED_INDEX)
                {
                    mxlSleepForNs(1'000'000);
                    continue;
                }
                // Index is the end of the batch.
                if (index < batch)
                {
                    mxlSleepForNs(1'000'000);
                    continue;
                }
                auto slices = mxlMutableWrappedMultiBufferSlice{};
                if (mxlFlowWriterOpenSamples(writer, index, batch, &slices) != MXL_STATUS_OK)
                {
                    mxlSleepForNs(1'000'000);
                    continue;
                }
                auto const first = index - batch + 1;
                fill_float32_tone(samples.data(), batch, kAudioSampleRate, kToneHertz, first);
                for (auto ch = std::size_t{0}; ch < slices.count; ++ch)
                {
                    copy_floats_to_channel(slices, ch, samples.data(), batch);
                }
                if (mxlFlowWriterCommitSamples(writer) != MXL_STATUS_OK)
                {
                    mxlFlowWriterCancelSamples(writer);
                }
                auto const wait_ns = mxlGetNsUntilIndex(index + batch, &rate);
                if ((wait_ns != MXL_UNDEFINED_INDEX) && (wait_ns > 0))
                {
                    mxlSleepForNs(wait_ns);
                }
            }
            mxlReleaseFlowWriter(session->instance, writer);
        }

        void start_worker(ProducerSession* session, SenderWorker& worker)
        {
            stop_worker(worker);
            worker.stop.store(false);
            if (worker.video)
            {
                worker.thread = std::thread(video_loop, session, &worker);
            }
            else
            {
                worker.thread = std::thread(audio_loop, session, &worker);
            }
        }

        void apply_sender_state(ProducerSession* session, SenderWorker& worker, bool active)
        {
            auto const lock = std::scoped_lock{worker.mutex};
            if ((active == worker.want_active) && (worker.thread.joinable() == active))
            {
                return;
            }
            worker.want_active = active;
            if (active)
            {
                start_worker(session, worker);
            }
            else
            {
                stop_worker(worker);
            }
        }

        bool handle_connection_activated(NvNmosNodeServer* server, NvNmosSide side, char const* name, char const* transport_file)
        {
            if (side != NVNMOS_SIDE_SENDER)
            {
                return true;
            }
            auto* session = static_cast<ProducerSession*>(server->user_data);
            auto* worker = session->worker_for(name);
            if (worker == nullptr)
            {
                std::cerr << "unknown sender " << (name ? name : "") << '\n';
                return false;
            }
            apply_sender_state(session, *worker, transport_file != nullptr);
            std::cout << worker->name << (transport_file != nullptr ? " sender enabled" : " sender disabled") << '\n';
            std::cout.flush();
            return true;
        }
    }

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

        auto session = ProducerSession{};
        session.video.name = kVideoSenderName;
        session.video.video = true;
        session.audio.name = kAudioSenderName;
        session.audio.video = false;

        auto const seed = std::string{"mxl-nmos-producer:"} + std::to_string(options.http_port);
        char video_flow_id[NVNMOS_ID_LEN]{};
        char audio_flow_id[NVNMOS_ID_LEN]{};
        auto const video_flow_name = mxl_flow_id_seed_name(kVideoSenderName);
        auto const audio_flow_name = mxl_flow_id_seed_name(kAudioSenderName);
        if (!nmos_make_flow_id(seed.c_str(), video_flow_name.c_str(), video_flow_id, sizeof video_flow_id) ||
            !nmos_make_flow_id(seed.c_str(), audio_flow_name.c_str(), audio_flow_id, sizeof audio_flow_id))
        {
            std::cerr << "failed to compute MXL flow ids\n";
            return EXIT_FAILURE;
        }
        session.video.flow_def = video_sender_flow_def(identity, video_flow_id);
        session.audio.flow_def = audio_sender_flow_def(identity, audio_flow_id);

        session.instance = mxlCreateInstance(options.domain_path.c_str(), "{}");
        if (session.instance == nullptr)
        {
            std::cerr << "failed to create MXL instance\n";
            return EXIT_FAILURE;
        }

        char const* host_addresses[] = {options.host_address.c_str()};
        char const* functions[] = {"MXL example"};
        auto asset = NvNmosAssetConfig{};
        asset.manufacturer = "NVIDIA";
        asset.product = "mxl-nmos-c-example";
        asset.instance_id = "producer";
        asset.functions = functions;
        asset.num_functions = 1;

        NvNmosSenderConfig senders[2]{};
        senders[0].transport = NVNMOS_TRANSPORT_MXL;
        senders[0].transport_file = session.video.flow_def.c_str();
        senders[1].transport = NVNMOS_TRANSPORT_MXL;
        senders[1].transport_file = session.audio.flow_def.c_str();

        auto node = NvNmosNodeConfig{};
        node.host_addresses = host_addresses;
        node.num_host_addresses = 1;
        node.http_port = options.http_port;
        node.label = "mxl-nmos-producer";
        node.description = "MXL test-pattern producer";
        node.asset_tags = &asset;
        node.seed = seed.c_str();
        node.senders = senders;
        node.num_senders = 2;
        node.connection_activated = &handle_connection_activated;
        node.log_callback = &handle_log;
        node.log_level = NVNMOS_LOG_WARNING;

        session.server.user_data = &session;
        if (!create_nmos_node_server(&node, &session.server))
        {
            std::cerr << "failed to create NvNmos Node server\n";
            mxlDestroyInstance(session.instance);
            return EXIT_FAILURE;
        }

        apply_sender_state(&session, session.video, true);
        apply_sender_state(&session, session.audio, true);
        if (!nmos_connection_activate(&session.server, NVNMOS_SIDE_SENDER, kVideoSenderName, session.video.flow_def.c_str()) ||
            !nmos_connection_activate(&session.server, NVNMOS_SIDE_SENDER, kAudioSenderName, session.audio.flow_def.c_str()))
        {
            std::cerr << "failed to report sender activation\n";
            apply_sender_state(&session, session.video, false);
            apply_sender_state(&session, session.audio, false);
            destroy_nmos_node_server(&session.server);
            mxlDestroyInstance(session.instance);
            return EXIT_FAILURE;
        }

        struct sigaction action{};
        action.sa_handler = on_signal;
        sigemptyset(&action.sa_mask);
        sigaction(SIGINT, &action, nullptr);
        sigaction(SIGTERM, &action, nullptr);

        std::cout << "listening on http://" << options.host_address << ':' << options.http_port << '\n';
        std::cout << "seed " << seed << '\n';
        std::cout << "video sender flow id " << video_flow_id << '\n';
        std::cout << "audio sender flow id " << audio_flow_id << '\n';
        std::cout.flush();

        while (!g_interrupt.load())
        {
            mxlSleepForNs(50'000'000);
        }

        apply_sender_state(&session, session.video, false);
        apply_sender_state(&session, session.audio, false);
        destroy_nmos_node_server(&session.server);
        mxlDestroyInstance(session.instance);
        return EXIT_SUCCESS;
    }
}
