// SPDX-License-Identifier: MIT
/**
 * @file srtos.h
 * @brief SRTOS public interface.
 * @details
 *          Applications register callbacks with macros; the scheduler discovers them at startup.
 *
 *          Module responsibilities:
 *          - Define the shared descriptors stored in the linker-managed registry
 *          - Register initialization callbacks and periodic tasks
 *          - Start the scheduler and report elapsed time in milliseconds
 *
 *          Design notes:
 *          - C11 compatible
 *          - No dynamic memory allocation
 *          - ISR-safe path should be explicitly documented
 *          - Hardware access should be abstracted through HAL / BSP
 *
 * @author Max.Li
 * @date 2026-07-17
 * @version 1.0.0
 *
 * Copyright (c) 2026 Max.Li.
 * All rights reserved.
 *
 * This file is licensed under the MIT License.
 * See the LICENSE file in the project root for full license text.
 */

#ifndef SRTOS_H
#define SRTOS_H

#include <stddef.h>
#include <stdint.h>

/* Both supported compilers emit registration records into this linker section. */
#define SRTOS_REG_ATTR __attribute__((used, section("srtos_registry")))

#ifndef SRTOS_PORT_TICKS_PER_MS
#define SRTOS_PORT_TICKS_PER_MS 1u
#endif
#if (SRTOS_PORT_TICKS_PER_MS < 1) || (SRTOS_PORT_TICKS_PER_MS > UINT32_MAX)
#error "SRTOS_PORT_TICKS_PER_MS must be a positive 32-bit tick count."
#endif

#ifndef SRTOS_TASK_RUNTIME_STACK_WORDS
#define SRTOS_TASK_RUNTIME_STACK_WORDS 512u
#endif

#ifndef SRTOS_TASK_CONTEXT_POOL_WORDS
#define SRTOS_TASK_CONTEXT_POOL_WORDS 1024u
#endif

#ifndef SRTOS_TASK_SLICE_TICKS
#define SRTOS_TASK_SLICE_TICKS 1u
#endif

#if (SRTOS_TASK_SLICE_TICKS == 0u)
#error "SRTOS_TASK_SLICE_TICKS must be greater than zero."
#endif

/* Elapsed task periods at which to discard older releases and resynchronize. */
#ifndef SRTOS_TASK_RESYNC_PERIODS
#define SRTOS_TASK_RESYNC_PERIODS 2u
#endif

#if (SRTOS_TASK_RESYNC_PERIODS < 1) || (SRTOS_TASK_RESYNC_PERIODS > UINT32_MAX)
#error "SRTOS_TASK_RESYNC_PERIODS must be in the range 1 to UINT32_MAX."
#endif

#define SRTOS_TASK_CONTEXT_POOL_FAULT        0u
#define SRTOS_TASK_CONTEXT_POOL_KEEP_RUNNING 1u

#ifndef SRTOS_TASK_CONTEXT_POOL_FULL_POLICY
#define SRTOS_TASK_CONTEXT_POOL_FULL_POLICY SRTOS_TASK_CONTEXT_POOL_FAULT
#endif

typedef struct reg_init
{
    struct reg_init *next;
    int8_t priority;
    void (*p_func)(void);
} reg_init_t;

typedef struct reg_task_t
{
    uint32_t t_period;
    uint32_t time_last;
    void (*p_func)(void);
    const char *p_name;

    struct reg_task_t *next;         /* Period-ordered registration list. */
    struct reg_task_t *p_ready_next; /* Runnable FIFO. */
    uint8_t is_ready;
    uint8_t is_running;
    uint32_t *p_sp;
    uint32_t *p_stack;
    uint32_t *p_snapshot;
    uint32_t snapshot_words;
    uint32_t snapshot_capacity_words;
    uint8_t state;
    uint8_t first_slice_pending;
} reg_task_t;

typedef enum
{
    SRTOS_ENTRY_INIT,
    SRTOS_ENTRY_TASK,
} srtos_entry_kind_t;

typedef struct
{
    srtos_entry_kind_t kind;
    union
    {
        reg_init_t *init;
        reg_task_t *task;
    } callback;
} reg_srtos_entry_t;

/** @brief Register a startup callback. Lower order values run first. */
#define SRTOS_REG_INIT(order_, fn_)                                                     \
    static reg_init_t reg_init_##fn_ = {.priority = (int8_t)(order_), .p_func = (fn_)}; \
    static const reg_srtos_entry_t srtos_init_entry_##fn_ SRTOS_REG_ATTR = {            \
        .kind = SRTOS_ENTRY_INIT, .callback.init = &reg_init_##fn_,                     \
    };

/** @brief Register a periodic callback with a positive, whole millisecond period. */
#define SRTOS_REG_TASK(period_ms_, fn_)                                               \
    _Static_assert((((period_ms_) | 0) > 0) &&                                        \
                   ((uintmax_t)(period_ms_) <= UINT32_MAX / SRTOS_PORT_TICKS_PER_MS), \
                   "SRTOS task period must fit the scheduler tick counter");          \
    static reg_task_t reg_task_##fn_ = {                                              \
        .t_period = (uint32_t)(period_ms_) * SRTOS_PORT_TICKS_PER_MS,                 \
        .p_func = (fn_),                                                              \
        .p_name = #fn_,                                                               \
    };                                                                                \
    static const reg_srtos_entry_t srtos_task_entry_##fn_ SRTOS_REG_ATTR = {          \
        .kind = SRTOS_ENTRY_TASK, .callback.task = &reg_task_##fn_,                   \
    };

/** @brief Initialize the scheduler and run registered initialization callbacks. */
void srtos_init(void);
/** @brief Dispatch ready tasks from the main loop. */
void srtos_run(void);
/** @brief Return elapsed milliseconds modulo 2^32. */
uint32_t srtos_elapsed_ms(void);

#endif /* SRTOS_H */
