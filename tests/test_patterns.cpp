// SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
// SPDX-License-Identifier: Apache-2.0

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <vector>
#include "common/pattern.hpp"

namespace
{
    int failures = 0;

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
        std::uint32_t const word = static_cast<std::uint32_t>(frame[0]) | (static_cast<std::uint32_t>(frame[1]) << 8) |
                                   (static_cast<std::uint32_t>(frame[2]) << 16) | (static_cast<std::uint32_t>(frame[3]) << 24);
        return static_cast<std::uint16_t>((word >> 10) & 0x3ffu);
    }
}

int main()
{
    using namespace mxl_nmos_example;
    EXPECT(v210_line_stride(kVideoWidth) == 5120);
    EXPECT(v210_frame_size(kVideoWidth, kVideoHeight) == 5120 * 1080);

    std::vector<std::uint8_t> frame0(v210_frame_size(kVideoWidth, kVideoHeight));
    std::vector<std::uint8_t> frame1(frame0.size());
    fill_v210_colour_bars(frame0.data(), frame0.size(), kVideoWidth, kVideoHeight, 0);
    fill_v210_colour_bars(frame1.data(), frame1.size(), kVideoWidth, kVideoHeight, 240);
    EXPECT(frame0 != frame1);
    EXPECT(first_luma(frame0) > 600);

    std::vector<float> tone(48);
    fill_float32_tone(tone.data(), tone.size(), kAudioSampleRate, kToneHertz, 0);
    EXPECT(std::fabs(tone[0]) < 1e-6f);
    EXPECT(std::fabs(tone[12] - 1.0f) < 1e-5f);
    EXPECT(std::fabs(tone[24]) < 1e-5f);

    if (failures != 0)
    {
        std::cerr << failures << " assertion(s) failed\n";
        return EXIT_FAILURE;
    }
    std::cout << "pattern tests passed\n";
    return EXIT_SUCCESS;
}
