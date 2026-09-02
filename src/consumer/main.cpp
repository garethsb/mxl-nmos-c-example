// SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
// SPDX-License-Identifier: Apache-2.0

#include "common/app.hpp"

int main(int argc, char* argv[])
{
    return mxl_nmos_example::run_example_app(argv[0], "mxl-nmos-consumer", false, argc, argv);
}
