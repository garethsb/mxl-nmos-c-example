// SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
// SPDX-License-Identifier: Apache-2.0

#include "pattern.hpp"
#include <cmath>
#include <cstring>
#include <algorithm>

namespace mxl_nmos_example
{
    namespace
    {
        struct Ycbcr
        {
            std::uint16_t y;
            std::uint16_t cb;
            std::uint16_t cr;
        };

        // 75% BT.709 colour bars in 10-bit studio range (black 64, white 940, chroma 512).
        Ycbcr const kBars[8] = {
            {721, 512, 512},
            {674, 176, 543},
            {581, 589, 176},
            {534, 253, 207},
            {251, 771, 817},
            {204, 435, 848},
            {111, 848, 481},
            {64,  512, 512},
        };

        void write_le32(std::uint8_t* destination, std::uint32_t value)
        {
            destination[0] = static_cast<std::uint8_t>(value);
            destination[1] = static_cast<std::uint8_t>(value >> 8U);
            destination[2] = static_cast<std::uint8_t>(value >> 16U);
            destination[3] = static_cast<std::uint8_t>(value >> 24U);
        }

        Ycbcr sample_bar(int x, int width, int origin)
        {
            auto const shifted = (x + origin) % width;
            auto const bar = std::clamp(shifted * 8 / width, 0, 7);
            return kBars[bar];
        }
    }

    void fill_v210_colour_bars(std::uint8_t* destination, std::size_t destination_size, int width, int height, int origin)
    {
        auto const stride = v210_line_stride(width);
        auto const needed = stride * static_cast<std::size_t>(height);
        if ((destination == nullptr) || (destination_size < needed) || (width < 2) || (height < 1))
        {
            return;
        }

        auto const wrapped_origin = ((origin % width) + width) % width;
        for (auto y = 0; y < height; ++y)
        {
            auto* line = destination + (static_cast<std::size_t>(y) * stride);
            for (auto x = 0; x < width; x += 6)
            {
                auto const p0 = sample_bar(x, width, wrapped_origin);
                auto const p1 = sample_bar(std::min(x + 1, width - 1), width, wrapped_origin);
                auto const p2 = sample_bar(std::min(x + 2, width - 1), width, wrapped_origin);
                auto const p3 = sample_bar(std::min(x + 3, width - 1), width, wrapped_origin);
                auto const p4 = sample_bar(std::min(x + 4, width - 1), width, wrapped_origin);
                auto const p5 = sample_bar(std::min(x + 5, width - 1), width, wrapped_origin);

                write_le32(line + 0, (p0.cb & 0x3FFU) | ((p0.y & 0x3FFU) << 10U) | ((p0.cr & 0x3FFU) << 20U));
                write_le32(line + 4, (p1.y & 0x3FFU) | ((p2.cb & 0x3FFU) << 10U) | ((p2.y & 0x3FFU) << 20U));
                write_le32(line + 8, (p2.cr & 0x3FFU) | ((p3.y & 0x3FFU) << 10U) | ((p4.cb & 0x3FFU) << 20U));
                write_le32(line + 12, (p4.y & 0x3FFU) | ((p4.cr & 0x3FFU) << 10U) | ((p5.y & 0x3FFU) << 20U));
                line += 16;
            }
        }
    }

    void fill_float32_tone(float* destination, std::size_t sample_count, int sample_rate, int tone_hertz, std::uint64_t first_sample_index)
    {
        if ((destination == nullptr) || (sample_count == 0) || (sample_rate <= 0))
        {
            return;
        }
        auto const step = 2.0 * 3.14159265358979323846 * static_cast<double>(tone_hertz) / static_cast<double>(sample_rate);
        // The tone repeats every second. An index since the epoch is too large for an accurate phase in a double, so use the index
        // within the second.
        auto const first = first_sample_index % static_cast<std::uint64_t>(sample_rate);
        for (auto i = std::size_t{0}; i < sample_count; ++i)
        {
            destination[i] = static_cast<float>(std::sin(step * static_cast<double>(first + i)));
        }
    }
}
