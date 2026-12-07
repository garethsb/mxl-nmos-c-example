// SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
// SPDX-License-Identifier: Apache-2.0

#ifndef MXL_NMOS_EXAMPLE_PATTERN_HPP
#define MXL_NMOS_EXAMPLE_PATTERN_HPP

#include <cstddef>
#include <cstdint>

namespace mxl_nmos_example
{
    constexpr inline int kVideoWidth = 1920;
    constexpr inline int kVideoHeight = 1080;
    constexpr inline int kGrainRateNumerator = 25;
    constexpr inline int kGrainRateDenominator = 1;
    constexpr inline int kAudioSampleRate = 48000;
    constexpr inline int kAudioChannels = 2;
    constexpr inline int kToneHertz = 1000;
    constexpr inline int kAudioBatchSamples = 480;

    constexpr inline std::size_t v210_line_stride(int width)
    {
        return static_cast<std::size_t>((width + 5) / 6) * 16;
    }

    constexpr inline std::size_t v210_frame_size(int width, int height)
    {
        return v210_line_stride(width) * static_cast<std::size_t>(height);
    }

    // 10-bit v210 colour bars. `origin` shifts the bars horizontally so motion is
    // visible and tests can distinguish successive frames.
    void fill_v210_colour_bars(std::uint8_t* destination, std::size_t destination_size, int width, int height, int origin);

    void fill_float32_tone(float* destination, std::size_t sample_count, int sample_rate, int tone_hertz, std::uint64_t first_sample_index);
}

#endif
