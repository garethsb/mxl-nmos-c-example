// SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
// SPDX-License-Identifier: Apache-2.0

#ifndef MXL_NMOS_EXAMPLE_JSON_HPP
#define MXL_NMOS_EXAMPLE_JSON_HPP

// Include picojson with 64-bit integer support, and without the GCC warnings that it raises, so that the build can use -Werror.
#ifndef PICOJSON_USE_INT64
#   define PICOJSON_USE_INT64
#endif
#ifdef __GNUC__
#   pragma GCC diagnostic push
#   pragma GCC diagnostic ignored "-Wparentheses"
#   ifndef __clang__
#      pragma GCC diagnostic ignored "-Wmaybe-uninitialized"
#   endif
#endif
#include <picojson.h>
#ifdef __GNUC__
#   pragma GCC diagnostic pop
#endif

#endif
