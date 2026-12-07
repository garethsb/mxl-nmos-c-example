// SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
// SPDX-License-Identifier: Apache-2.0

#ifndef MXL_NMOS_EXAMPLE_CONSUMER_HPP
#define MXL_NMOS_EXAMPLE_CONSUMER_HPP

#include "common/domain.hpp"
#include "common/options.hpp"

namespace mxl_nmos_example
{
    /**
     * Run the consumer until a signal or a fatal MXL error. The consumer is an NMOS Node with a video and an audio MXL receiver.
     * When a controller connects a receiver through IS-05, the consumer reads the MXL flow named in the transport file.
     * \param[in] options The command-line options.
     * \param[in] identity The MXL domain to advertise.
     * \return The process exit code.
     */
    int run_consumer(Options const& options, DomainIdentity const& identity);
}

#endif
