/* SPDX-License-Identifier: MIT */
/**
 * @file demo.c
 * @brief Hardware-independent demo with 3 startup callbacks and 3 periodic tasks.
 */
#include "srtos.h"

/* RAM-only demo; watch these counters with a debugger. */
volatile uint32_t demo_init_order; /* Initialization order marker; 123 indicates the expected sequence. */
volatile uint32_t demo_task_calls[3]; /* Invocation totals for the 1 ms, 10 ms, and 100 ms callbacks. */
volatile uint32_t demo_task_last_ms[3]; /* Latest invocation tick in milliseconds for each demo callback. */

/** @brief Start the RAM-only initialization order marker with digit 1. */
static void demo_init_first(void)
{
    demo_init_order = 1u;
}

/** @brief Append digit 2 so the startup order can be checked in a debugger. */
static void demo_init_second(void)
{
    demo_init_order = (demo_init_order * 10u) + 2u;
}

/** @brief Append digit 3 to complete the expected startup order marker. */
static void demo_init_third(void)
{
    demo_init_order = (demo_init_order * 10u) + 3u;
}

/** @brief Record the invocation count and latest tick for the 1 ms task. */
static void demo_task_first(void)
{
    ++demo_task_calls[0];
    demo_task_last_ms[0] = srtos_elapsed_ms();
}

/** @brief Record the invocation count and latest tick for the 10 ms task. */
static void demo_task_second(void)
{
    ++demo_task_calls[1];
    demo_task_last_ms[1] = srtos_elapsed_ms();
}

/** @brief Record the invocation count and latest tick for the 100 ms task. */
static void demo_task_third(void)
{
    ++demo_task_calls[2];
    demo_task_last_ms[2] = srtos_elapsed_ms();
}

SRTOS_REG_INIT(10u, demo_init_first);
SRTOS_REG_INIT(20u, demo_init_second);
SRTOS_REG_INIT(30u, demo_init_third);

SRTOS_REG_TASK(1u, demo_task_first);
SRTOS_REG_TASK(10u, demo_task_second);
SRTOS_REG_TASK(100u, demo_task_third);
