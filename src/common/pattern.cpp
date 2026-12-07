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

        // 75% colour bars in 10-bit studio range (black 64, white 940, chroma 512).
        Ycbcr const kBars[8] = {
            {721, 512, 512},
            {646, 176, 567},
            {525, 625, 176},
            {450, 289, 231},
            {335, 735, 793},
            {260, 399, 848},
            {139, 848, 457},
            {64,  512, 512},
        };

        void write_le32(std::uint8_t* destination, std::uint32_t value)
        {
            destination[0] = static_cast<std::uint8_t>(value);
            destination[1] = static_cast<std::uint8_t>(value >> 8);
            destination[2] = static_cast<std::uint8_t>(value >> 16);
            destination[3] = static_cast<std::uint8_t>(value >> 24);
        }

        Ycbcr sample_bar(int x, int width, int origin)
        {
            int const shifted = (x + origin) % width;
            int const bar = shifted * 8 / width;
            return kBars[bar < 0 ? 0 : (bar > 7 ? 7 : bar)];
        }
    }

    void fill_v210_colour_bars(std::uint8_t* destination, std::size_t destination_size, int width, int height, int origin)
    {
        std::size_t const stride = v210_line_stride(width);
        std::size_t const needed = stride * static_cast<std::size_t>(height);
        if (destination == nullptr || destination_size < needed || width < 2 || height < 1)
        {
            return;
        }

        int const wrapped_origin = ((origin % width) + width) % width;
        for (int y = 0; y < height; ++y)
        {
            std::uint8_t* line = destination + static_cast<std::size_t>(y) * stride;
            for (int x = 0; x < width; x += 6)
            {
                Ycbcr const p0 = sample_bar(x, width, wrapped_origin);
                Ycbcr const p1 = sample_bar(std::min(x + 1, width - 1), width, wrapped_origin);
                Ycbcr const p2 = sample_bar(std::min(x + 2, width - 1), width, wrapped_origin);
                Ycbcr const p3 = sample_bar(std::min(x + 3, width - 1), width, wrapped_origin);
                Ycbcr const p4 = sample_bar(std::min(x + 4, width - 1), width, wrapped_origin);
                Ycbcr const p5 = sample_bar(std::min(x + 5, width - 1), width, wrapped_origin);

                write_le32(line + 0, (p0.cb & 0x3ffu) | ((p0.y & 0x3ffu) << 10) | ((p0.cr & 0x3ffu) << 20));
                write_le32(line + 4, (p1.y & 0x3ffu) | ((p2.cb & 0x3ffu) << 10) | ((p2.y & 0x3ffu) << 20));
                write_le32(line + 8, (p2.cr & 0x3ffu) | ((p3.y & 0x3ffu) << 10) | ((p4.cb & 0x3ffu) << 20));
                write_le32(line + 12, (p4.y & 0x3ffu) | ((p4.cr & 0x3ffu) << 10) | ((p5.y & 0x3ffu) << 20));
                line += 16;
            }
        }
    }

    void fill_float32_tone(float* destination, std::size_t sample_count, int sample_rate, int tone_hertz, std::uint64_t first_sample_index)
    {
        if (destination == nullptr || sample_count == 0 || sample_rate <= 0)
        {
            return;
        }
        double const step = 2.0 * 3.14159265358979323846 * static_cast<double>(tone_hertz) / static_cast<double>(sample_rate);
        for (std::size_t i = 0; i < sample_count; ++i)
        {
            destination[i] = static_cast<float>(std::sin(step * static_cast<double>(first_sample_index + i)));
        }
    }
}
