// SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
// SPDX-License-Identifier: Apache-2.0

#ifndef MXL_NMOS_EXAMPLE_UUID_HPP
#define MXL_NMOS_EXAMPLE_UUID_HPP

#include <cstddef>
#include <string_view>

namespace mxl_nmos_example
{
    /**
     * Check that a string has the UUID form used by MXL domain files and NMOS ids: lowercase hexadecimal in 8-4-4-4-12 groups.
     * The version and variant digits are not checked.
     * \param[in] value The string to check.
     * \return true if the string has that form.
     */
    inline bool is_uuid(std::string_view value)
    {
        if (value.size() != 36)
        {
            return false;
        }
        for (auto i = std::size_t{0}; i < value.size(); ++i)
        {
            if ((i == 8) || (i == 13) || (i == 18) || (i == 23))
            {
                if (value[i] != '-')
                {
                    return false;
                }
                continue;
            }
            auto const c = value[i];
            if (((c < '0') || (c > '9')) && ((c < 'a') || (c > 'f')))
            {
                return false;
            }
        }
        return true;
    }
}

#endif
