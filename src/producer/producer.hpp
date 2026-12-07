// SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
// SPDX-License-Identifier: Apache-2.0

#ifndef MXL_NMOS_EXAMPLE_PRODUCER_HPP
#define MXL_NMOS_EXAMPLE_PRODUCER_HPP

#include "common/domain.hpp"
#include "common/options.hpp"

namespace mxl_nmos_example
{
    int run_producer(Options const& options, DomainIdentity const& identity);
}

#endif
