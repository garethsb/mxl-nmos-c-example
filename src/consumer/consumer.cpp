// SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
// SPDX-License-Identifier: Apache-2.0

#include "consumer.hpp"
#include <chrono>
#include <csignal>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <atomic>
#include <filesystem>
#include <iostream>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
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

        bool payload_nonzero(std::uint8_t const* data, std::uint32_t size)
        {
            if ((data == nullptr) || (size == 0))
            {
                return false;
            }
            for (auto i = std::uint32_t{0}; i < size; ++i)
            {
                if (data[i] != 0)
                {
                    return true;
                }
            }
            return false;
        }

        bool samples_nonzero(mxlWrappedMultiBufferSlice const& slices)
        {
            for (auto ch = std::size_t{0}; ch < slices.count; ++ch)
            {
                for (auto const& part : slices.base.fragments)
                {
                    if ((part.pointer == nullptr) || (part.size == 0))
                    {
                        continue;
                    }
                    auto const* bytes = static_cast<std::uint8_t const*>(part.pointer) + (ch * slices.stride);
                    for (auto i = std::size_t{0}; i < part.size; ++i)
                    {
                        if (bytes[i] != 0)
                        {
                            return true;
                        }
                    }
                }
            }
            return false;
        }

        struct ReceiverWorker
        {
            std::string name;
            bool video = false;
            std::mutex mutex;
            std::optional<std::string> flow_id;
            std::atomic<bool> stop{true};
            std::thread thread;
        };

        struct ConsumerSession
        {
            mxlInstance instance{};
            NvNmosNodeServer server{};
            ReceiverWorker video;
            ReceiverWorker audio;

            ReceiverWorker* worker_for(char const* name)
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

        void stop_worker(ReceiverWorker& worker)
        {
            worker.stop.store(true);
            if (worker.thread.joinable())
            {
                worker.thread.join();
            }
        }

        void maybe_log(std::chrono::steady_clock::time_point& last, char const* line)
        {
            auto const now = std::chrono::steady_clock::now();
            if ((now - last) < std::chrono::seconds(1))
            {
                return;
            }
            last = now;
            std::cout << line << '\n';
            std::cout.flush();
        }

        bool flow_reader_gone(mxlStatus status)
        {
            return (status == MXL_ERR_FLOW_INVALID) || (status == MXL_ERR_INVALID_FLOW_READER) || (status == MXL_ERR_FLOW_NOT_FOUND);
        }

        bool open_flow_reader(ConsumerSession const* session, ReceiverWorker const* worker, std::string const& flow_id, mxlFlowReader* reader)
        {
            while (!worker->stop.load())
            {
                if (mxlCreateFlowReader(session->instance, flow_id.c_str(), "{}", reader) == MXL_STATUS_OK)
                {
                    return true;
                }
                mxlSleepForNs(50'000'000);
            }
            return false;
        }

        void video_loop(ConsumerSession const* session, ReceiverWorker const* worker, std::string const& flow_id)
        {
            auto grains = std::uint64_t{0};
            auto last_index = std::optional<std::uint64_t>{};
            auto last_status = std::chrono::steady_clock::time_point{};
            auto last_timeout = std::chrono::steady_clock::time_point{};
            while (!worker->stop.load())
            {
                mxlFlowReader reader = nullptr;
                if (!open_flow_reader(session, worker, flow_id, &reader))
                {
                    return;
                }
                while (!worker->stop.load())
                {
                    auto runtime = mxlFlowRuntimeInfo{};
                    auto status = mxlFlowReaderGetRuntimeInfo(reader, &runtime);
                    if (flow_reader_gone(status))
                    {
                        break;
                    }
                    if ((status != MXL_STATUS_OK) || (runtime.headIndex == 0))
                    {
                        mxlSleepForNs(20'000'000);
                        continue;
                    }
                    if (last_index && (runtime.headIndex == *last_index))
                    {
                        auto active = false;
                        if ((mxlIsFlowActive(session->instance, flow_id.c_str(), &active) != MXL_STATUS_OK) || !active)
                        {
                            break;
                        }
                        mxlSleepForNs(20'000'000);
                        continue;
                    }
                    auto grain = mxlGrainInfo{};
                    std::uint8_t* payload = nullptr;
                    status = mxlFlowReaderGetGrain(reader, runtime.headIndex, 500'000'000, &grain, &payload);
                    if (flow_reader_gone(status))
                    {
                        break;
                    }
                    if (status == MXL_ERR_TIMEOUT)
                    {
                        maybe_log(last_timeout, "video timeout waiting for grain");
                        continue;
                    }
                    if (status != MXL_STATUS_OK)
                    {
                        maybe_log(last_timeout, "video reader error");
                        mxlSleepForNs(50'000'000);
                        continue;
                    }
                    last_index = runtime.headIndex;
                    ++grains;
                    auto const nonzero = payload_nonzero(payload, grain.grainSize);
                    if ((grains == 1) || ((grains % 25) == 0))
                    {
                        std::cout
                            << "video grains=" << grains << " last_index=" << grain.index << (nonzero ? " payload=nonzero" : " payload=zero") << '\n';
                        std::cout.flush();
                        last_status = std::chrono::steady_clock::now();
                    }
                    else
                    {
                        (void)last_status;
                    }
                }
                mxlReleaseFlowReader(session->instance, reader);
            }
        }

        void audio_loop(ConsumerSession const* session, ReceiverWorker const* worker, std::string const& flow_id)
        {
            auto const batch = static_cast<std::size_t>(kAudioBatchSamples);
            auto samples = std::uint64_t{0};
            auto last_index = std::optional<std::uint64_t>{};
            auto last_timeout = std::chrono::steady_clock::time_point{};
            while (!worker->stop.load())
            {
                mxlFlowReader reader = nullptr;
                if (!open_flow_reader(session, worker, flow_id, &reader))
                {
                    return;
                }
                while (!worker->stop.load())
                {
                    auto runtime = mxlFlowRuntimeInfo{};
                    auto status = mxlFlowReaderGetRuntimeInfo(reader, &runtime);
                    if (flow_reader_gone(status))
                    {
                        break;
                    }
                    if ((status != MXL_STATUS_OK) || (runtime.headIndex < batch))
                    {
                        mxlSleepForNs(10'000'000);
                        continue;
                    }
                    if (last_index && (runtime.headIndex == *last_index))
                    {
                        auto active = false;
                        if ((mxlIsFlowActive(session->instance, flow_id.c_str(), &active) != MXL_STATUS_OK) || !active)
                        {
                            break;
                        }
                        mxlSleepForNs(10'000'000);
                        continue;
                    }
                    auto slices = mxlWrappedMultiBufferSlice{};
                    status = mxlFlowReaderGetSamples(reader, runtime.headIndex, batch, 500'000'000, &slices);
                    if (flow_reader_gone(status))
                    {
                        break;
                    }
                    if ((status == MXL_ERR_TIMEOUT) || (status == MXL_ERR_OUT_OF_RANGE_TOO_EARLY))
                    {
                        maybe_log(last_timeout, "audio timeout waiting for samples");
                        continue;
                    }
                    if (status != MXL_STATUS_OK)
                    {
                        maybe_log(last_timeout, "audio reader error");
                        mxlSleepForNs(50'000'000);
                        continue;
                    }
                    last_index = runtime.headIndex;
                    samples += batch;
                    auto const nonzero = samples_nonzero(slices);
                    if ((samples == batch) || ((samples % (batch * 10)) == 0))
                    {
                        std::cout << "audio samples=" << samples << " last_index=" << runtime.headIndex
                                  << (nonzero ? " payload=nonzero" : " payload=zero") << '\n';
                        std::cout.flush();
                    }
                }
                mxlReleaseFlowReader(session->instance, reader);
            }
        }

        void start_worker(ConsumerSession* session, ReceiverWorker& worker, std::string const& flow_id)
        {
            stop_worker(worker);
            worker.stop.store(false);
            if (worker.video)
            {
                worker.thread = std::thread(video_loop, session, &worker, flow_id);
            }
            else
            {
                worker.thread = std::thread(audio_loop, session, &worker, flow_id);
            }
        }

        void apply_receiver_state(ConsumerSession* session, ReceiverWorker& worker, std::optional<std::string> const& flow_id)
        {
            auto const lock = std::scoped_lock{worker.mutex};
            if (!flow_id)
            {
                worker.flow_id.reset();
                stop_worker(worker);
                return;
            }
            worker.flow_id = flow_id;
            start_worker(session, worker, *flow_id);
        }

        bool handle_connection_activated(NvNmosNodeServer* server, NvNmosSide side, char const* name, char const* transport_file)
        {
            if (side != NVNMOS_SIDE_RECEIVER)
            {
                return true;
            }
            auto* session = static_cast<ConsumerSession*>(server->user_data);
            auto* worker = session->worker_for(name);
            if (worker == nullptr)
            {
                std::cerr << "unknown receiver " << (name ? name : "") << '\n';
                return false;
            }
            auto flow_id = std::optional<std::string>{};
            if (transport_file != nullptr)
            {
                flow_id = flow_id_from_transport_file(transport_file);
                if (!flow_id)
                {
                    // Enable without a flow identity is a deactivation, not an error.
                    std::cout << worker->name << " enabled without a flow id; stopping reader\n";
                    std::cout.flush();
                }
            }
            apply_receiver_state(session, *worker, flow_id);
            return true;
        }
    }

    int run_consumer(Options const& options, DomainIdentity const& identity)
    {
        auto ec = std::error_code{};
        std::filesystem::create_directories(options.domain_path, ec);

        auto is_tmpfs = false;
        if ((mxlIsTmpFs(options.domain_path.c_str(), &is_tmpfs) != MXL_STATUS_OK) || !is_tmpfs)
        {
            std::cerr << "MXL domain path must be on tmpfs (typically under /dev/shm)\n";
            return EXIT_FAILURE;
        }

        auto session = ConsumerSession{};
        session.video.name = kVideoReceiverName;
        session.video.video = true;
        session.audio.name = kAudioReceiverName;
        session.audio.video = false;

        auto const video_def = video_receiver_flow_def(identity);
        auto const audio_def = audio_receiver_flow_def(identity);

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
        asset.instance_id = "consumer";
        asset.functions = functions;
        asset.num_functions = 1;

        NvNmosReceiverConfig receivers[2]{};
        receivers[0].transport = NVNMOS_TRANSPORT_MXL;
        receivers[0].transport_file = video_def.c_str();
        receivers[1].transport = NVNMOS_TRANSPORT_MXL;
        receivers[1].transport_file = audio_def.c_str();

        auto const seed = std::string{"mxl-nmos-consumer:"} + std::to_string(options.http_port);
        auto node = NvNmosNodeConfig{};
        node.host_addresses = host_addresses;
        node.num_host_addresses = 1;
        node.http_port = options.http_port;
        node.label = "mxl-nmos-consumer";
        node.description = "MXL consumer";
        node.asset_tags = &asset;
        node.seed = seed.c_str();
        node.receivers = receivers;
        node.num_receivers = 2;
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

        struct sigaction action{};
        action.sa_handler = on_signal;
        sigemptyset(&action.sa_mask);
        sigaction(SIGINT, &action, nullptr);
        sigaction(SIGTERM, &action, nullptr);

        std::cout << "listening on http://" << options.host_address << ':' << options.http_port << '\n';
        std::cout << "seed " << seed << '\n';
        std::cout << "waiting for IS-05 activation\n";
        std::cout.flush();

        while (!g_interrupt.load())
        {
            mxlSleepForNs(50'000'000);
        }

        apply_receiver_state(&session, session.video, std::nullopt);
        apply_receiver_state(&session, session.audio, std::nullopt);
        destroy_nmos_node_server(&session.server);
        mxlDestroyInstance(session.instance);
        return EXIT_SUCCESS;
    }
}
