// SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
// SPDX-License-Identifier: Apache-2.0

#ifndef MXL_NMOS_EXAMPLE_PRODUCER_HPP
#define MXL_NMOS_EXAMPLE_PRODUCER_HPP

#include "common/domain.hpp"
#include "common/options.hpp"

namespace mxl_nmos_example
{
    /**
     * Run the producer until a signal or a fatal MXL error. The producer is an NMOS Node with a video and an audio MXL sender,
     * which write colour bars and a tone. Disabling a sender through IS-05 stops its writer, and enabling it starts the writer again.
     * \param[in] options The command-line options.
     * \param[in] identity The MXL domain to advertise.
     * \return The process exit code.
     */
    int run_producer(Options const& options, DomainIdentity const& identity);
}

#endif
