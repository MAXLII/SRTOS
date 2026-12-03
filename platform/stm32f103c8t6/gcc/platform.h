/* SPDX-License-Identifier: MIT */
/** @file platform.h
 *  @brief STM32F103C8T6 stack requirement and GCC registry bounds.
 */
#ifndef SRTOS_PLATFORM_H
#define SRTOS_PLATFORM_H

#include "srtos.h"

extern const reg_srtos_entry_t __srtos_start[];
extern const reg_srtos_entry_t __srtos_end[];
#define SRTOS_REGISTRY_BEGIN __srtos_start
#define SRTOS_REGISTRY_END   __srtos_end

#define SRTOS_PORT_MIN_STACK_WORDS 33u

#endif /* SRTOS_PLATFORM_H */
