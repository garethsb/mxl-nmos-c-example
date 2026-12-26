// SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
// SPDX-License-Identifier: Apache-2.0

#include <chrono>
#include <csignal>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <sstream>
#include <string>
#include <thread>
#include <vector>
#include <nvnmos.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <mxl/flow.h>
#include <mxl/mxl.h>
#include <mxl/time.h>
#include "common/flow_def.hpp"
#include "common/pattern.hpp"

#ifndef PRODUCER_PATH
#   define PRODUCER_PATH ""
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
            if (WIFEXITED(status))
            {
                return WEXITSTATUS(status);
            }
            return -1;
        }

        int wait_for_exit(std::chrono::milliseconds timeout)
        {
            auto const deadline = std::chrono::steady_clock::now() + timeout;
            while ((pid_ > 0) && (std::chrono::steady_clock::now() < deadline))
            {
                auto status = 0;
                if (waitpid(pid_, &status, WNOHANG) == pid_)
                {
                    pid_ = -1;
                    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
            }
            return -1;
        }

    private:
        pid_t pid_ = -1;
    };

    pid_t start_producer(char const* domain, unsigned int port)
    {
        auto const pid = fork();
        if (pid == 0)
        {
            auto const port_text = std::to_string(port);
            char* const args[] = {
                const_cast<char*>(PRODUCER_PATH),
                const_cast<char*>("--domain"),
                const_cast<char*>(domain),
                const_cast<char*>("--http-port"),
                const_cast<char*>(port_text.c_str()),
                const_cast<char*>("--host-address"),
                const_cast<char*>("127.0.0.1"),
                nullptr,
            };
            execv(PRODUCER_PATH, args);
            _exit(127);
        }
        return pid;
    }
}

int main()
{
    auto tmpfs = false;
    if ((mxlIsTmpFs("/dev/shm", &tmpfs) != MXL_STATUS_OK) || !tmpfs)
    {
        std::cout << "skipping producer integration: /dev/shm is not tmpfs\n";
        return 77;
    }
    if (std::strlen(PRODUCER_PATH) == 0)
    {
        std::cerr << "PRODUCER_PATH is not set\n";
        return EXIT_FAILURE;
    }

    auto const domain_path = fs::path{"/dev/shm"} / ("mxl-nmos-c-example-itest-" + std::to_string(getpid()));
    auto ec = std::error_code{};
    fs::remove_all(domain_path, ec);
    fs::create_directories(domain_path);

    auto const port = 13210U;
    auto const pid = start_producer(domain_path.string().c_str(), port);
    if (pid <= 0)
    {
        std::cerr << "fork failed\n";
        fs::remove_all(domain_path, ec);
        return EXIT_FAILURE;
    }
    auto child = ChildProcess{pid};

    auto status = 0;
    auto body = std::string{};
    auto ready = false;
    for (int i = 0; i < 100; ++i)
    {
        if (http_get("127.0.0.1", port, "/x-nmos/node/v1.3/self/", status, body) && (status == 200))
        {
            ready = true;
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
    }
    EXPECT(ready);
    EXPECT(body.find("mxl-nmos-producer") != std::string::npos);

    auto instance = mxlCreateInstance(domain_path.string().c_str(), "{}");
    EXPECT(instance != nullptr);
    auto const video_flow_id = mxl_flow_id_for(port, mxl_nmos_example::kVideoSenderName);
    EXPECT(!video_flow_id.empty());
    char nmos_flow_id[NVNMOS_ID_LEN]{};
    EXPECT(nmos_make_flow_id(producer_seed_for(port).c_str(), mxl_nmos_example::kVideoSenderName, nmos_flow_id, sizeof nmos_flow_id));
    EXPECT(video_flow_id != nmos_flow_id);
    auto reader = mxlFlowReader{};
    if (instance != nullptr)
    {
        EXPECT(mxlCreateFlowReader(instance, video_flow_id.c_str(), "{}", &reader) == MXL_STATUS_OK);
    }

    auto first = std::uint64_t{0};
    auto saw_head = false;
    for (int i = 0; i < 100; ++i)
    {
        auto runtime = mxlFlowRuntimeInfo{};
        if ((instance != nullptr) && (mxlFlowReaderGetRuntimeInfo(reader, &runtime) == MXL_STATUS_OK) && (runtime.headIndex != 0))
        {
            first = runtime.headIndex;
            saw_head = true;
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    EXPECT(saw_head);

    auto grains = 0;
    if (saw_head)
    {
        for (int i = 0; i < 10; ++i)
        {
            auto grain = mxlGrainInfo{};
            std::uint8_t* payload = nullptr;
            if (mxlFlowReaderGetGrain(reader, first + static_cast<std::uint64_t>(i), 2'000'000'000, &grain, &payload) == MXL_STATUS_OK)
            {
                ++grains;
                EXPECT(payload != nullptr);
                EXPECT(grain.grainSize == mxl_nmos_example::v210_frame_size(mxl_nmos_example::kVideoWidth, mxl_nmos_example::kVideoHeight));
            }
        }
    }
    EXPECT(grains >= 10);

    // Stop the process for longer than the ring buffer holds. The writer must skip the missed grains instead of writing them all.
    if (saw_head)
    {
        kill(pid, SIGSTOP);
        std::this_thread::sleep_for(std::chrono::seconds(1));
        auto runtime = mxlFlowRuntimeInfo{};
        EXPECT(mxlFlowReaderGetRuntimeInfo(reader, &runtime) == MXL_STATUS_OK);
        auto const stopped = runtime.headIndex;
        kill(pid, SIGCONT);
        // The process can commit one grain that it had already opened. Look for the first head after that.
        for (int i = 0; (i < 2000) && (runtime.headIndex <= (stopped + 1)); ++i)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            EXPECT(mxlFlowReaderGetRuntimeInfo(reader, &runtime) == MXL_STATUS_OK);
        }
        EXPECT(runtime.headIndex > (stopped + 10));
    }

    auto const seed = producer_seed_for(port);
    char sender_id[NVNMOS_ID_LEN]{};
    EXPECT(nmos_make_sender_id(seed.c_str(), mxl_nmos_example::kVideoSenderName, sender_id, sizeof sender_id));
    auto const staged = std::string{"/x-nmos/connection/v1.2/single/senders/"} + sender_id + "/staged";
    auto const disable = std::string{R"({"master_enable":false,"activation":{"mode":"activate_immediate"}})"};
    auto const enable = std::string{R"({"master_enable":true,"activation":{"mode":"activate_immediate"}})"};

    auto patch_status = 0;
    auto patch_body = std::string{};
    EXPECT(http_patch("127.0.0.1", port, staged, disable, patch_status, patch_body));
    EXPECT((patch_status == 200) || (patch_status == 202));

    auto inactive = false;
    auto frozen = first;
    if (instance != nullptr)
    {
        auto before = mxlFlowRuntimeInfo{};
        if (mxlFlowReaderGetRuntimeInfo(reader, &before) == MXL_STATUS_OK)
        {
            frozen = before.headIndex;
        }
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(500));
    if (instance != nullptr)
    {
        auto after = mxlFlowRuntimeInfo{};
        if (mxlFlowReaderGetRuntimeInfo(reader, &after) == MXL_STATUS_OK)
        {
            inactive = after.headIndex <= frozen + 2;
        }
    }
    EXPECT(inactive);

    EXPECT(http_patch("127.0.0.1", port, staged, enable, patch_status, patch_body));
    EXPECT((patch_status == 200) || (patch_status == 202));

    if (instance != nullptr)
    {
        mxlReleaseFlowReader(instance, reader);
        reader = {};
        auto reopened = false;
        for (int i = 0; i < 50; ++i)
        {
            if (mxlCreateFlowReader(instance, video_flow_id.c_str(), "{}", &reader) == MXL_STATUS_OK)
            {
                reopened = true;
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
        EXPECT(reopened);
    }

    auto advanced = false;
    for (int i = 0; i < 50; ++i)
    {
        auto runtime = mxlFlowRuntimeInfo{};
        if ((instance != nullptr) && (mxlFlowReaderGetRuntimeInfo(reader, &runtime) == MXL_STATUS_OK) && (runtime.headIndex > first))
        {
            advanced = true;
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    EXPECT(advanced);

    if (instance != nullptr)
    {
        mxlReleaseFlowReader(instance, reader);
        mxlDestroyInstance(instance);
    }

    auto const exit_code = child.interrupt_and_wait();
    EXPECT(exit_code == 0);

    fs::remove_all(domain_path, ec);

    // The producer cannot create its flows in a read-only domain, so it must exit with a failure code.
    // Root ignores the directory permissions, so this check needs an unprivileged user.
    if (geteuid() != 0)
    {
        fs::create_directories(domain_path);
        fs::permissions(domain_path, fs::perms::owner_read | fs::perms::owner_exec);
        auto failing = ChildProcess{start_producer(domain_path.string().c_str(), port + 1)};
        auto const failing_exit_code = failing.wait_for_exit(std::chrono::seconds(10));
        EXPECT(failing_exit_code == EXIT_FAILURE);
        fs::permissions(domain_path, fs::perms::owner_all);
        fs::remove_all(domain_path, ec);
    }

    if (failures != 0)
    {
        std::cerr << failures << " assertion(s) failed\n";
        return EXIT_FAILURE;
    }
    std::cout << "producer integration tests passed\n";
    return EXIT_SUCCESS;
}
