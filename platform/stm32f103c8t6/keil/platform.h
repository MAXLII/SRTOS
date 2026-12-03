/* SPDX-License-Identifier: MIT */
/** @file platform.h
 *  @brief STM32F103C8T6 stack requirement and KEIL registry bounds.
 */
#ifndef SRTOS_PLATFORM_H
#define SRTOS_PLATFORM_H

#include "srtos.h"

extern const reg_srtos_entry_t Image$$SRTOS_REGISTRY$$Base[];
extern const reg_srtos_entry_t Image$$SRTOS_REGISTRY$$Limit[];
#define SRTOS_REGISTRY_BEGIN Image$$SRTOS_REGISTRY$$Base
#define SRTOS_REGISTRY_END   Image$$SRTOS_REGISTRY$$Limit

#define SRTOS_PORT_MIN_STACK_WORDS 33u

#endif /* SRTOS_PLATFORM_H */
