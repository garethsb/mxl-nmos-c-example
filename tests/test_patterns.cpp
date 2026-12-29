// SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
// SPDX-License-Identifier: Apache-2.0

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <algorithm>
#include <iostream>
#include <vector>
#include "common/pattern.hpp"

namespace
{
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

    std::uint16_t first_luma(std::vector<std::uint8_t> const& frame)
    {
        auto const word = static_cast<std::uint32_t>(frame[0]) | (static_cast<std::uint32_t>(frame[1]) << 8U) |
                          (static_cast<std::uint32_t>(frame[2]) << 16U) | (static_cast<std::uint32_t>(frame[3]) << 24U);
        return static_cast<std::uint16_t>((word >> 10U) & 0x3FFU);
    }

    // Compare each bar with the values that the BT.709 luma coefficients give for 75% R'G'B'.
    void check_bt709_bars(std::vector<std::uint8_t> const& frame)
    {
        constexpr double rgb[8][3] = {
            {1, 1, 1},
            {1, 1, 0},
            {0, 1, 1},
            {0, 1, 0},
            {1, 0, 1},
            {1, 0, 0},
            {0, 0, 1},
            {0, 0, 0},
        };
        for (auto bar = std::size_t{0}; bar < 8; ++bar)
        {
            auto const r = 0.75 * rgb[bar][0];
            auto const g = 0.75 * rgb[bar][1];
            auto const b = 0.75 * rgb[bar][2];
            auto const y = (0.2126 * r) + (0.7152 * g) + (0.0722 * b);
            // Check the group of 6 pixels that holds the middle of the bar. The first word of a group holds Cb, Y and Cr of its first pixel.
            auto const middle = (((2 * bar) + 1) * static_cast<std::size_t>(mxl_nmos_example::kVideoWidth)) / 16;
            auto const* const group = frame.data() + ((middle / 6) * 16);
            auto const word = static_cast<std::uint32_t>(group[0]) | (static_cast<std::uint32_t>(group[1]) << 8U) |
                              (static_cast<std::uint32_t>(group[2]) << 16U) | (static_cast<std::uint32_t>(group[3]) << 24U);
            EXPECT((word & 0x3FFU) == std::lround(512.0 + (896.0 * (b - y) / 1.8556)));
            EXPECT(((word >> 10U) & 0x3FFU) == std::lround(64.0 + (876.0 * y)));
            EXPECT(((word >> 20U) & 0x3FFU) == std::lround(512.0 + (896.0 * (r - y) / 1.5748)));
        }
    }
}

int main()
{
    using namespace mxl_nmos_example;
    EXPECT(v210_line_stride(kVideoWidth) == 5120);
    EXPECT(v210_frame_size(kVideoWidth, kVideoHeight) == (std::size_t{5120} * 1080));

    auto frame0 = std::vector<std::uint8_t>(v210_frame_size(kVideoWidth, kVideoHeight));
    auto frame1 = std::vector<std::uint8_t>(frame0.size());
    fill_v210_colour_bars(frame0.data(), frame0.size(), kVideoWidth, kVideoHeight, 0);
    fill_v210_colour_bars(frame1.data(), frame1.size(), kVideoWidth, kVideoHeight, 240);
    EXPECT(frame0 != frame1);
    EXPECT(first_luma(frame0) > 600);
    check_bt709_bars(frame0);

    auto tone = std::vector<float>(48);
    fill_float32_tone(tone.data(), tone.size(), kAudioSampleRate, kToneHertz, 0);
    EXPECT(std::fabs(tone[0]) < 1e-6f);
    EXPECT(std::fabs(tone[12] - 1.0f) < 1e-5f);
    EXPECT(std::fabs(tone[24]) < 1e-5f);

    // A 48 kHz sample index in the year 2026, at the start of a second.
    auto const epoch_index = std::uint64_t{1'798'286'794} * kAudioSampleRate;
    auto epoch_tone = std::vector<float>(tone.size());
    fill_float32_tone(epoch_tone.data(), epoch_tone.size(), kAudioSampleRate, kToneHertz, epoch_index);
    auto largest_error = 0.0f;
    for (auto i = std::size_t{0}; i < tone.size(); ++i)
    {
        largest_error = std::max(largest_error, std::fabs(epoch_tone[i] - tone[i]));
    }
    EXPECT(largest_error < 1e-6f);

    if (failures != 0)
    {
        std::cerr << failures << " assertion(s) failed\n";
        return EXIT_FAILURE;
    }
    std::cout << "pattern tests passed\n";
    return EXIT_SUCCESS;
}
