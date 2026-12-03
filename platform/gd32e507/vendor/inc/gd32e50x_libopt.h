// SPDX-License-Identifier: MIT
/**
 * @file gd32e50x_libopt.h
 * @brief GD32E507 standard peripheral library selection.
 * @details
 *          This file is part of the base project.
 *
 *          Module responsibilities:
 *          - Collect the GD32E507 standard peripheral driver headers
 *          - Provide the library option header expected by gd32e50x.h
 *          - Keep platform source files independent of vendor include paths
 *
 *          Design notes:
 *          - C11 compatible
 *          - No dynamic memory allocation
 *          - The GD32E50X_CL device family is selected by the build system
 *          - Hardware access remains inside the vendor peripheral library
 *
 * @author Max.Li
 * @date 2026-08-08
 * @version 1.0.0
 *
 * Copyright (c) 2026 Max.Li.
 * All rights reserved.
 *
 * This file is licensed under the MIT License.
 * See the LICENSE file in the project root for full license text.
 */

#ifndef GD32E50X_LIBOPT_H
#define GD32E50X_LIBOPT_H

#include "gd32e50x_fmc.h"
#include "gd32e50x_misc.h"
#include "gd32e50x_pmu.h"
#include "gd32e50x_rcu.h"

#endif /* GD32E50X_LIBOPT_H */
