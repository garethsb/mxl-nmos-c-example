// SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
// SPDX-License-Identifier: Apache-2.0

#include <chrono>
#include <csignal>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <thread>
#include <vector>
#include <fcntl.h>
#include <nvnmos.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <mxl/mxl.h>
#include "common/flow_def.hpp"

#ifndef PRODUCER_PATH
#   define PRODUCER_PATH ""
#endif
#ifndef CONSUMER_PATH
#   define CONSUMER_PATH ""
#endif

namespace
{
    namespace fs = std::filesystem;

    auto failures = 0;

    void expect(bool condition, char const* expression)
    {
        if (!condition)
        {
            std::cerr << "FAIL: " << expression << '\n';
            ++failures;
        }
    }

#define EXPECT(condition) expect(static_cast<bool>(condition), #condition)

    std::string producer_seed_for(unsigned int port)
    {
        return std::string{"mxl-nmos-producer:"} + std::to_string(port);
    }

    std::string mxl_flow_id_for(unsigned int port, char const* sender_name)
    {
        char id[NVNMOS_ID_LEN]{};
        auto const seed = producer_seed_for(port);
        auto const name = mxl_nmos_example::mxl_flow_id_seed_name(sender_name);
        if (!nmos_make_flow_id(seed.c_str(), name.c_str(), id, sizeof id))
        {
            return {};
        }
        return id;
    }

    bool http_exchange(char const* host, unsigned int port, std::string const& request, int& status, std::string& body)
    {
        auto const fd = ::socket(AF_INET, SOCK_STREAM, 0);
        if (fd < 0)
        {
            return false;
        }
        auto addr = sockaddr_in{};
        addr.sin_family = AF_INET;
        addr.sin_port = htons(static_cast<std::uint16_t>(port));
        if (inet_pton(AF_INET, host, &addr.sin_addr) != 1)
        {
            ::close(fd);
            return false;
        }
        if (::connect(fd, reinterpret_cast<sockaddr*>(&addr), sizeof addr) != 0)
        {
            ::close(fd);
            return false;
        }
        auto sent = std::size_t{0};
        while (sent < request.size())
        {
            auto const n = ::send(fd, request.data() + sent, request.size() - sent, 0);
            if (n <= 0)
            {
                ::close(fd);
                return false;
            }
            sent += static_cast<std::size_t>(n);
        }
        auto response = std::string{};
        char buffer[4096];
        for (;;)
        {
            auto const n = ::recv(fd, buffer, sizeof buffer, 0);
            if (n < 0)
            {
                ::close(fd);
                return false;
            }
            if (n == 0)
            {
                break;
            }
            response.append(buffer, static_cast<std::size_t>(n));
        }
        ::close(fd);
        auto const header_end = response.find("\r\n\r\n");
        if (header_end == std::string::npos)
        {
            return false;
        }
        auto line = std::istringstream(response.substr(0, response.find("\r\n")));
        auto http = std::string{};
        line >> http >> status;
        body = response.substr(header_end + 4);
        return status != 0;
    }

    bool http_get(char const* host, unsigned int port, char const* path, int& status, std::string& body)
    {
        auto request = std::ostringstream{};
        request << "GET " << path << " HTTP/1.1\r\nHost: " << host << ':' << port << "\r\nConnection: close\r\n\r\n";
        return http_exchange(host, port, request.str(), status, body);
    }

    bool http_patch(char const* host, unsigned int port, std::string const& path, std::string const& json, int& status, std::string& body)
    {
        auto request = std::ostringstream{};
        request << "PATCH " << path << " HTTP/1.1\r\nHost: " << host << ':' << port
                << "\r\nContent-Type: application/json\r\nContent-Length: " << json.size() << "\r\nConnection: close\r\n\r\n"
                << json;
        return http_exchange(host, port, request.str(), status, body);
    }

    class ChildProcess
    {
    public:
        explicit ChildProcess(pid_t pid)
            : pid_(pid)
        {}

        ChildProcess(ChildProcess const&) = delete;
        ChildProcess& operator=(ChildProcess const&) = delete;

        ~ChildProcess()
        {
            if (pid_ > 0)
            {
                kill(pid_, SIGINT);
                waitpid(pid_, nullptr, 0);
            }
        }

        int interrupt_and_wait()
        {
            if (pid_ <= 0)
            {
                return -1;
            }
            kill(pid_, SIGINT);
            auto status = 0;
            waitpid(pid_, &status, 0);
            pid_ = -1;
            return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
        }

    private:
        pid_t pid_ = -1;
    };

    pid_t start_logged(char const* binary, char const* domain, unsigned int port, char const* log_path)
    {
        auto const pid = fork();
        if (pid == 0)
        {
            auto const fd = ::open(log_path, O_CREAT | O_WRONLY | O_TRUNC | O_CLOEXEC, 0644);
            if (fd >= 0)
            {
                dup2(fd, STDOUT_FILENO);
                dup2(fd, STDERR_FILENO);
                ::close(fd);
            }
            auto const port_text = std::to_string(port);
            char* const args[] = {
                const_cast<char*>(binary),
                const_cast<char*>("--domain"),
                const_cast<char*>(domain),
                const_cast<char*>("--http-port"),
                const_cast<char*>(port_text.c_str()),
                const_cast<char*>("--host-address"),
                const_cast<char*>("127.0.0.1"),
                nullptr,
            };
            execv(binary, args);
            _exit(127);
        }
        return pid;
    }

    bool wait_http(char const* host, unsigned int port, char const* path, char const* needle)
    {
        auto status = 0;
        auto body = std::string{};
        for (int i = 0; i < 100; ++i)
        {
            if (http_get(host, port, path, status, body) && (status == 200) && ((needle == nullptr) || (body.find(needle) != std::string::npos)))
            {
                return true;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(200));
        }
        return false;
    }

    bool log_contains(fs::path const& log, char const* needle)
    {
        auto in = std::ifstream{log};
        auto const text = std::string{std::istreambuf_iterator<char>{in}, std::istreambuf_iterator<char>{}};
        return text.find(needle) != std::string::npos;
    }

    bool wait_log(fs::path const& log, char const* needle, int attempts = 80)
    {
        for (int i = 0; i < attempts; ++i)
        {
            if (log_contains(log, needle))
            {
                return true;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
        return false;
    }

    int count_needle(fs::path const& log, char const* needle)
    {
        auto in = std::ifstream{log};
        auto const text = std::string{std::istreambuf_iterator<char>{in}, std::istreambuf_iterator<char>{}};
        auto n = 0;
        for (std::size_t pos = 0; (pos = text.find(needle, pos)) != std::string::npos; pos += std::strlen(needle))
        {
            ++n;
        }
        return n;
    }

    std::string connect_json(char const* flow_id)
    {
        auto json = std::ostringstream{};
        json << R"({"master_enable":true,"activation":{"mode":"activate_immediate"},)"
             << R"("transport_params":[{"mxl_flow_id":")" << flow_id << R"("}]})";
        return json.str();
    }
}

int main()
{
    auto tmpfs = false;
    if ((mxlIsTmpFs("/dev/shm", &tmpfs) != MXL_STATUS_OK) || !tmpfs)
    {
        std::cout << "skipping consumer integration: /dev/shm is not tmpfs\n";
        return 77;
    }

    auto domain_path = fs::path{"/dev/shm"};
    domain_path /= std::string{"mxl-nmos-c-example-citest-"} + std::to_string(getpid());
    auto ec = std::error_code{};
    fs::remove_all(domain_path, ec);
    fs::create_directories(domain_path);
    auto const consumer_log = domain_path / "consumer.log";

    auto const producer_port = 13220U;
    auto const consumer_port = 13221U;
    auto const producer_pid = start_logged(PRODUCER_PATH, domain_path.string().c_str(), producer_port, "/dev/null");
    auto const consumer_pid = start_logged(CONSUMER_PATH, domain_path.string().c_str(), consumer_port, consumer_log.c_str());
    if ((producer_pid <= 0) || (consumer_pid <= 0))
    {
        std::cerr << "fork failed\n";
        fs::remove_all(domain_path, ec);
        return EXIT_FAILURE;
    }
    auto producer = ChildProcess{producer_pid};
    auto consumer = ChildProcess{consumer_pid};

    EXPECT(wait_http("127.0.0.1", producer_port, "/x-nmos/node/v1.3/self/", "mxl-nmos-producer"));
    EXPECT(wait_http("127.0.0.1", consumer_port, "/x-nmos/node/v1.3/self/", "mxl-nmos-consumer"));

    auto const consumer_seed = std::string{"mxl-nmos-consumer:"} + std::to_string(consumer_port);
    char video_rx[NVNMOS_ID_LEN]{};
    char audio_rx[NVNMOS_ID_LEN]{};
    EXPECT(nmos_make_receiver_id(consumer_seed.c_str(), mxl_nmos_example::kVideoReceiverName, video_rx, sizeof video_rx));
    EXPECT(nmos_make_receiver_id(consumer_seed.c_str(), mxl_nmos_example::kAudioReceiverName, audio_rx, sizeof audio_rx));

    auto const staged = [](char const* id)
    {
        return std::string{"/x-nmos/connection/v1.2/single/receivers/"} + id + "/staged";
    };

    auto const video_flow_id = mxl_flow_id_for(producer_port, mxl_nmos_example::kVideoSenderName);
    auto const audio_flow_id = mxl_flow_id_for(producer_port, mxl_nmos_example::kAudioSenderName);
    EXPECT(!video_flow_id.empty());
    EXPECT(!audio_flow_id.empty());

    auto status = 0;
    auto body = std::string{};
    EXPECT(http_patch("127.0.0.1", consumer_port, staged(video_rx), connect_json(video_flow_id.c_str()), status, body));
    EXPECT((status == 200) || (status == 202));
    EXPECT(http_patch("127.0.0.1", consumer_port, staged(audio_rx), connect_json(audio_flow_id.c_str()), status, body));
    EXPECT((status == 200) || (status == 202));

    EXPECT(wait_log(consumer_log, "video grains="));
    EXPECT(wait_log(consumer_log, "payload=nonzero"));
    EXPECT(wait_log(consumer_log, "audio samples="));

    auto const disable = std::string{R"({"master_enable":false,"activation":{"mode":"activate_immediate"}})"};
    EXPECT(http_patch("127.0.0.1", consumer_port, staged(video_rx), disable, status, body));
    EXPECT((status == 200) || (status == 202));
    std::this_thread::sleep_for(std::chrono::milliseconds(400));
    auto const video_after_disable = count_needle(consumer_log, "video grains=");
    std::this_thread::sleep_for(std::chrono::milliseconds(500));
    EXPECT(count_needle(consumer_log, "video grains=") == video_after_disable);
    EXPECT(wait_log(consumer_log, "audio samples="));

    auto const enable_no_id = std::string{
        R"({"master_enable":true,"activation":{"mode":"activate_immediate"},"transport_params":[{"mxl_flow_id":null}]})"};
    EXPECT(http_patch("127.0.0.1", consumer_port, staged(video_rx), enable_no_id, status, body));
    EXPECT((status == 200) || (status == 202));
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    auto const video_after_null = count_needle(consumer_log, "video grains=");
    std::this_thread::sleep_for(std::chrono::milliseconds(400));
    EXPECT(count_needle(consumer_log, "video grains=") == video_after_null);

    for (int i = 0; i < 3; ++i)
    {
        EXPECT(http_patch("127.0.0.1", consumer_port, staged(video_rx), connect_json(video_flow_id.c_str()), status, body));
        EXPECT((status == 200) || (status == 202));
        EXPECT(http_patch("127.0.0.1", consumer_port, staged(video_rx), disable, status, body));
        EXPECT((status == 200) || (status == 202));
    }
    EXPECT(http_patch("127.0.0.1", consumer_port, staged(video_rx), connect_json(video_flow_id.c_str()), status, body));
    EXPECT(wait_log(consumer_log, "video grains="));

    // Activation must fail when the flow does not exist, and succeed again for a flow that does.
    EXPECT(http_patch("127.0.0.1", consumer_port, staged(video_rx), connect_json("00000000-0000-4000-8000-000000000000"), status, body));
    EXPECT(status == 500);
    auto const video_after_failure = count_needle(consumer_log, "video grains=");
    EXPECT(http_patch("127.0.0.1", consumer_port, staged(video_rx), connect_json(video_flow_id.c_str()), status, body));
    EXPECT((status == 200) || (status == 202));
    std::this_thread::sleep_for(std::chrono::milliseconds(1500));
    EXPECT(count_needle(consumer_log, "video grains=") > video_after_failure);

    // Activation must fail for a flow of the wrong format, and the consumer must keep running.
    EXPECT(http_patch("127.0.0.1", consumer_port, staged(video_rx), connect_json(audio_flow_id.c_str()), status, body));
    EXPECT(status == 500);
    EXPECT(http_patch("127.0.0.1", consumer_port, staged(audio_rx), connect_json(video_flow_id.c_str()), status, body));
    EXPECT(status == 500);
    EXPECT(wait_log(consumer_log, "is not a video flow"));
    EXPECT(wait_log(consumer_log, "is not an audio flow"));
    auto const video_before_reconnect = count_needle(consumer_log, "video grains=");
    auto const audio_before_reconnect = count_needle(consumer_log, "audio samples=");
    EXPECT(http_patch("127.0.0.1", consumer_port, staged(video_rx), connect_json(video_flow_id.c_str()), status, body));
    EXPECT((status == 200) || (status == 202));
    EXPECT(http_patch("127.0.0.1", consumer_port, staged(audio_rx), connect_json(audio_flow_id.c_str()), status, body));
    EXPECT((status == 200) || (status == 202));
    std::this_thread::sleep_for(std::chrono::milliseconds(1500));
    EXPECT(count_needle(consumer_log, "video grains=") > video_before_reconnect);
    EXPECT(count_needle(consumer_log, "audio samples=") > audio_before_reconnect);

    EXPECT(producer.interrupt_and_wait() == 0);
    EXPECT(consumer.interrupt_and_wait() == 0);

    fs::remove_all(domain_path, ec);
    if (failures != 0)
    {
        std::cerr << failures << " assertion(s) failed\n";
        return EXIT_FAILURE;
    }
    std::cout << "consumer integration tests passed\n";
    return EXIT_SUCCESS;
}
