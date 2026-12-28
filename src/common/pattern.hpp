// SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
// SPDX-License-Identifier: Apache-2.0

#ifndef MXL_NMOS_EXAMPLE_PATTERN_HPP
#define MXL_NMOS_EXAMPLE_PATTERN_HPP

#include <cstddef>
#include <cstdint>

namespace mxl_nmos_example
{
    /** The video format: 1920x1080 progressive at 25 frames per second. */
    constexpr inline int kVideoWidth = 1920;
    constexpr inline int kVideoHeight = 1080;
    constexpr inline int kGrainRateNumerator = 25;
    constexpr inline int kGrainRateDenominator = 1;

    /** The audio format and the tone that the producer writes. */
    constexpr inline int kAudioSampleRate = 48000;
    constexpr inline int kAudioChannels = 2;
    constexpr inline int kToneHertz = 1000;

    /**
     * Get the size of one v210 line. Each group of 6 pixels takes 16 bytes.
     * \param[in] width The width in pixels.
     * \return The line size in bytes.
     */
    constexpr std::size_t v210_line_stride(int width)
    {
        return static_cast<std::size_t>((width + 5) / 6) * 16;
    }

    /**
     * Get the size of one v210 frame.
     * \param[in] width The width in pixels.
     * \param[in] height The height in lines.
     * \return The frame size in bytes.
     */
    constexpr std::size_t v210_frame_size(int width, int height)
    {
        return v210_line_stride(width) * static_cast<std::size_t>(height);
    }

    /**
     * Fill a v210 frame with 10-bit 75% BT.709 colour bars. Nothing is written if the buffer is too small.
     * \param[out] destination The frame buffer.
     * \param[in] destination_size The size of the frame buffer in bytes.
     * \param[in] width The width in pixels.
     * \param[in] height The height in lines.
     * \param[in] origin A horizontal shift in pixels, so that motion is visible and tests can tell successive frames apart.
     */
    void fill_v210_colour_bars(std::uint8_t* destination, std::size_t destination_size, int width, int height, int origin);

    /**
     * Fill a buffer with a sine tone.
     * \param[out] destination The samples.
     * \param[in] sample_count The number of samples to write.
     * \param[in] sample_rate The sample rate in Hz.
     * \param[in] tone_hertz The tone frequency in Hz.
     * \param[in] first_sample_index The index of the first sample, so that the tone is continuous across buffers.
     */
    void fill_float32_tone(float* destination, std::size_t sample_count, int sample_rate, int tone_hertz, std::uint64_t first_sample_index);
}

#endif
