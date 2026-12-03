// SPDX-License-Identifier: MIT
/**
 * @file srtos.c
 * @brief SRTOS runtime.
 * @details
 *          Applications register callbacks with macros; the scheduler discovers them at startup.
 *
 *          Module responsibilities:
 *          - Discover SRTOS registration records emitted by the linker
 *          - Run registered tasks on one shared runtime stack
 *          - Snapshot suspended task contexts into the fixed context pool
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

#include "srtos.h"
#include "srtos_irq.h"
#include "platform.h"

#include <stddef.h>
#include <string.h>

typedef struct
{
    uint32_t task_sp;
    uint32_t task_pc;
    uint32_t task_status;
    uint32_t task_stack_base;
    uint32_t task_stack_words;
    uint32_t task_frame_valid;
    uint32_t task_name;
    uint32_t task_stack_free_words;
    uint32_t task_context_pool_words;
    uint32_t task_context_pool_used;
    uint32_t task_context_pool_head;
    uint32_t task_context_pool_tail;
    uint32_t task_context_save_fail_count;
    uint32_t task_context_release_fail_count;
    uint32_t task_fault_reason;
    uint32_t task_fault_policy;
    uint32_t task_context_required_words;
    uint32_t task_runtime_stack_used_words;
    uint32_t task_activation_overrun_count;
    uint32_t task_activation_overrun_max_ticks;
} srtos_task_debug_t;

/* The debugger reads the port's register dump followed by scheduler diagnostics. */
static volatile struct
{
    srtos_port_fault_regs_t registers;
    srtos_task_debug_t task;
} g_srtos_fault_debug;

void srtos_irq_record_fault(uint32_t msp, uint32_t psp, uint32_t exc_return)
{
    srtos_port_capture_fault(&g_srtos_fault_debug.registers, msp, psp, exc_return);
}

/** @brief Task fault reasons reported by the scheduler. */
typedef enum
{
    SRTOS_TASK_FAULT_NONE = 0,                    /* No task fault is latched. */
    SRTOS_TASK_FAULT_CONTEXT_POOL_FULL = 1,        /* No suitable snapshot span was available. */
    SRTOS_TASK_FAULT_STACK_OVERFLOW = 2,             /* The outgoing stack pointer is outside the runtime stack. */
    SRTOS_TASK_FAULT_CONTEXT_RESTORE_OVERFLOW = 3, /* A recorded context cannot fit on the runtime stack. */
    SRTOS_TASK_FAULT_CONTEXT_RELEASE_ORDER = 4,    /* Snapshot reclamation violated FIFO order. */
    SRTOS_TASK_FAULT_RUNTIME_STACK_TOO_SMALL = 5,  /* The runtime stack cannot hold its initial frame. */
} srtos_task_fault_t;

volatile uint32_t srtos_tick_count; /* Number of scheduler ticks since initialization. */

static reg_task_t *p_task_first;

static volatile uint8_t task_scheduler_ready = 0u;
typedef enum
{
    TASK_STACK_STATE_SLEEPING = 0,
    TASK_STACK_STATE_READY_NEW,
    TASK_STACK_STATE_READY_OLD,
    TASK_STACK_STATE_RUNNING,
} task_stack_state_t;

#define TASK_STACK_FILL_WORD 0xA5A5A5A5u

#if (SRTOS_TASK_CONTEXT_POOL_FULL_POLICY != SRTOS_TASK_CONTEXT_POOL_FAULT) \
 && (SRTOS_TASK_CONTEXT_POOL_FULL_POLICY != SRTOS_TASK_CONTEXT_POOL_KEEP_RUNNING)
#error "Invalid SRTOS_TASK_CONTEXT_POOL_FULL_POLICY."
#endif

static reg_task_t *p_srtos_task_ready_first = NULL;
static reg_task_t *p_srtos_task_ready_tail  = NULL;
static reg_task_t *p_task_current           = NULL;
static uint8_t task_scheduler_started       = 0u;
_Alignas(8) static uint32_t task_runtime_stack[SRTOS_TASK_RUNTIME_STACK_WORDS];
static uint8_t task_stack_fill_initialized;
_Alignas(8) static uint32_t task_context_pool[SRTOS_TASK_CONTEXT_POOL_WORDS];
static uint32_t task_context_pool_head      = 0u;
static uint32_t task_context_pool_tail      = 0u;
static uint32_t task_context_pool_used      = 0u;
static uint32_t task_context_pool_gap_start = 0u;
static uint32_t task_context_pool_gap_words = 0u;
static uint32_t task_last_switch_tick       = 0u;
static uint8_t task_fault_active            = 0u;

static void srtos_task_ready_enqueue_unlocked(reg_task_t **first, reg_task_t **tail, reg_task_t *task);
static reg_task_t *srtos_task_ready_pop_unlocked(reg_task_t **first, reg_task_t **tail);
static void srtos_task_entry(void);
static void srtos_task_tick(void);
static void srtos_task_schedule_next(reg_task_t *task, uint32_t elapsed);
static uint32_t task_context_alloc(reg_task_t *task, uint32_t required_words);
static void task_context_release(reg_task_t *task);
static void task_context_release_gap_if_head(void);
static uint32_t *task_runtime_stack_low_get(void);
static uint32_t *task_runtime_stack_top_get(void);
static void task_stack_prepare_initial(reg_task_t *task);
static uint32_t task_stack_save(reg_task_t *task, uint32_t *sp);
static uint32_t *task_stack_restore(reg_task_t *task);
static uint32_t task_stack_free_words_get(const reg_task_t *task);
static reg_task_t *task_stack_pick_next(void);
static void task_slice_advance(void);
static void task_debug_context_pool_update(void);
static uint32_t task_runtime_stack_used_words_get(uint32_t *sp);
static void task_fault_set(srtos_task_fault_t reason,
                           const reg_task_t *task,
                           uint32_t *sp,
                           uint32_t required_words);
static uint32_t srtos_task_start_ready_new_inline(void);

static void srtos_task_insert_init(reg_task_t *task)
{
    if (task == NULL)
    {
        return;
    }

    task->p_sp                    = NULL;
    task->p_stack                 = task_runtime_stack_low_get();
    task->p_snapshot              = NULL;
    task->snapshot_words          = 0u;
    task->snapshot_capacity_words = 0u;
    task->state                   = (uint8_t)TASK_STACK_STATE_SLEEPING;
}

static void srtos_task_runtime_reset(void)
{
    p_srtos_task_ready_first    = NULL;
    p_srtos_task_ready_tail     = NULL;
    p_task_current              = NULL;
    task_scheduler_started      = 0u;
    task_context_pool_head      = 0u;
    task_context_pool_tail      = 0u;
    task_context_pool_used      = 0u;
    task_context_pool_gap_start = 0u;
    task_context_pool_gap_words = 0u;
    task_last_switch_tick       = 0u;
    task_fault_active           = 0u;
    (void)memset((void *)&g_srtos_fault_debug.task, 0, sizeof(g_srtos_fault_debug.task));
    g_srtos_fault_debug.task.task_fault_policy = SRTOS_TASK_CONTEXT_POOL_FULL_POLICY;
}

static uint32_t srtos_task_activate_if_due(reg_task_t *task, uint32_t elapsed)
{
    if (    (task == NULL)
         || (elapsed < task->t_period))
    {
        return 0u;
    }

    if (task->state != (uint8_t)TASK_STACK_STATE_SLEEPING)
    {
        /* Count deferred checks without consuming the pending release. */
        g_srtos_fault_debug.task.task_activation_overrun_count++;

        if (elapsed > g_srtos_fault_debug.task.task_activation_overrun_max_ticks)
        {
            g_srtos_fault_debug.task.task_activation_overrun_max_ticks = elapsed;
        }
        return 0u;
    }

    srtos_task_schedule_next(task, elapsed);
    task->state               = (uint8_t)TASK_STACK_STATE_READY_NEW;
    task->first_slice_pending = 1u;
    srtos_task_ready_enqueue_unlocked(&p_srtos_task_ready_first, &p_srtos_task_ready_tail, task);

    return 1u;
}

static uint32_t *task_runtime_stack_low_get(void)
{
    return &task_runtime_stack[0];
}

static uint32_t *task_runtime_stack_top_get(void)
{
    return (uint32_t *)((uintptr_t)&task_runtime_stack[SRTOS_TASK_RUNTIME_STACK_WORDS] & ~(uintptr_t)0x7u);
}

static uint32_t task_runtime_stack_used_words_get(uint32_t *sp)
{
    const uintptr_t low = (uintptr_t)task_runtime_stack_low_get();
    const uintptr_t top = (uintptr_t)task_runtime_stack_top_get();
    const uintptr_t address = (uintptr_t)sp;

    if ((address < low) || (address > top) || ((top - address) % sizeof(*sp) != 0u))
    {
        return 0u;
    }
    return (uint32_t)((top - address) / sizeof(*sp));
}

static void task_record_frame(uint32_t *sp)
{
    g_srtos_fault_debug.task.task_frame_valid =
        srtos_port_read_frame(sp, task_runtime_stack_used_words_get(sp),
                              &g_srtos_fault_debug.task.task_pc, &g_srtos_fault_debug.task.task_status);
}

static void task_fault_set(srtos_task_fault_t reason,
                           const reg_task_t *task,
                           uint32_t *sp,
                           uint32_t required_words)
{
    g_srtos_fault_debug.task.task_fault_reason             = reason;
    g_srtos_fault_debug.task.task_fault_policy             = SRTOS_TASK_CONTEXT_POOL_FULL_POLICY;
    g_srtos_fault_debug.task.task_context_required_words   = required_words;
    g_srtos_fault_debug.task.task_runtime_stack_used_words = task_runtime_stack_used_words_get(sp);
    g_srtos_fault_debug.task.task_sp                       = (uint32_t)(uintptr_t)sp;
    g_srtos_fault_debug.task.task_stack_base               = (uint32_t)(uintptr_t)task_runtime_stack_low_get();
    g_srtos_fault_debug.task.task_stack_words              = SRTOS_TASK_RUNTIME_STACK_WORDS;
    g_srtos_fault_debug.task.task_stack_free_words         = task_stack_free_words_get(task);

    if (task != NULL)
    {
        g_srtos_fault_debug.task.task_name = (uint32_t)(uintptr_t)task->p_name;
        task_record_frame(task->p_sp);
    }

    task_debug_context_pool_update();
    task_fault_active      = 1u;
    task_scheduler_started = 0u;
    srtos_port_fault();
}

static void srtos_task_schedule_next(reg_task_t *task, uint32_t elapsed)
{
    const uint32_t period = task->t_period;

    /* Keep phase below the resync threshold without overflowing its calculation. */
    if (    (period > (UINT32_MAX / SRTOS_TASK_RESYNC_PERIODS))
         || (elapsed < (period * SRTOS_TASK_RESYNC_PERIODS)))
    {
        task->time_last += period;
    }
    else
    {
        task->time_last += elapsed;
    }
}

static uint32_t task_context_alloc(reg_task_t *task, uint32_t required_words)
{
    uint32_t offset     = 0u;
    uint32_t free_words = 0u;

    if (task == NULL)
    {
        return 0u;
    }

    if (required_words == 0u)
    {
        return 1u;
    }

    if (required_words > SRTOS_TASK_RUNTIME_STACK_WORDS)
    {
        return 0u;
    }

    if (task->p_snapshot != NULL)
    {
        return (task->snapshot_capacity_words >= required_words) ? 1u : 0u;
    }

    if (task_context_pool_used >= SRTOS_TASK_CONTEXT_POOL_WORDS)
    {
        return 0u;
    }

    free_words = SRTOS_TASK_CONTEXT_POOL_WORDS - task_context_pool_used;

    if (required_words > free_words)
    {
        return 0u;
    }

    if (task_context_pool_tail >= task_context_pool_head)
    {
        if ((task_context_pool_tail + required_words) <= SRTOS_TASK_CONTEXT_POOL_WORDS)
        {
            offset = task_context_pool_tail;
            task_context_pool_tail += required_words;

            if (task_context_pool_tail >= SRTOS_TASK_CONTEXT_POOL_WORDS)
            {
                task_context_pool_tail = 0u;
            }
        }
        else
        {
            const uint32_t gap_words = SRTOS_TASK_CONTEXT_POOL_WORDS - task_context_pool_tail;

            if (    (required_words > task_context_pool_head)
                 || ((task_context_pool_used + gap_words + required_words) > SRTOS_TASK_CONTEXT_POOL_WORDS))
            {
                return 0u;
            }

            task_context_pool_gap_start = task_context_pool_tail;
            task_context_pool_gap_words = gap_words;
            task_context_pool_used += gap_words;
            task_context_pool_tail = 0u;

            offset                 = 0u;
            task_context_pool_tail = required_words;
        }
    }
    else
    {
        if ((task_context_pool_tail + required_words) > task_context_pool_head)
        {
            return 0u;
        }

        offset = task_context_pool_tail;
        task_context_pool_tail += required_words;
    }

    task->p_snapshot              = &task_context_pool[offset];
    task->snapshot_capacity_words = required_words;
    task_context_pool_used += required_words;
    task_debug_context_pool_update();

    return 1u;
}

static void task_context_release(reg_task_t *task)
{
    uint32_t offset = 0u;

    if (    (task == NULL)
         || (task->p_snapshot == NULL)
         || (task->snapshot_capacity_words == 0u))
    {
        return;
    }

    offset = (uint32_t)(task->p_snapshot - task_context_pool);
    task_context_release_gap_if_head();

    if (offset != task_context_pool_head)
    {
        g_srtos_fault_debug.task.task_context_release_fail_count++;
        task_fault_set(SRTOS_TASK_FAULT_CONTEXT_RELEASE_ORDER, task, task->p_sp, task->snapshot_capacity_words);
        return;
    }

    task_context_pool_head += task->snapshot_capacity_words;
    task_context_pool_used -= task->snapshot_capacity_words;

    if (task_context_pool_head >= SRTOS_TASK_CONTEXT_POOL_WORDS)
    {
        task_context_pool_head = 0u;
    }

    task_context_release_gap_if_head();

    task->p_snapshot              = NULL;
    task->snapshot_words          = 0u;
    task->snapshot_capacity_words = 0u;
    task_debug_context_pool_update();
}

static void task_context_release_gap_if_head(void)
{
    if (    (task_context_pool_gap_words != 0u)
         && (task_context_pool_head == task_context_pool_gap_start))
    {
        task_context_pool_head = 0u;
        task_context_pool_used -= task_context_pool_gap_words;
        task_context_pool_gap_start = 0u;
        task_context_pool_gap_words = 0u;
    }
}

static void task_stack_prepare_initial(reg_task_t *task)
{
    uint32_t *top = task_runtime_stack_top_get();

    if (task == NULL)
    {
        return;
    }

    if (SRTOS_TASK_RUNTIME_STACK_WORDS < SRTOS_PORT_MIN_STACK_WORDS)
    {
        task_fault_set(SRTOS_TASK_FAULT_RUNTIME_STACK_TOO_SMALL, task, NULL, SRTOS_PORT_MIN_STACK_WORDS);
        return;
    }

    if (task_stack_fill_initialized == 0u)
    {
        for (uint32_t i = 0u; i < SRTOS_TASK_RUNTIME_STACK_WORDS; ++i)
        {
            task_runtime_stack[i] = TASK_STACK_FILL_WORD;
        }
        task_stack_fill_initialized = 1u;
    }

    task->p_sp    = srtos_port_make_frame(top, srtos_task_entry);
    task->p_stack = task_runtime_stack_low_get();
}

/* Both stack storage areas are uint32_t arrays, word-aligned and disjoint. */
static void task_stack_copy(uint32_t *p_dst, const uint32_t *p_src, uint32_t words)
{
    while (words != 0u)
    {
        *p_dst = *p_src;
        ++p_dst;
        ++p_src;
        --words;
    }
}

static uint32_t task_stack_save(reg_task_t *task, uint32_t *sp)
{
    uint32_t *low       = task_runtime_stack_low_get();
    uint32_t *top       = task_runtime_stack_top_get();
    uint32_t used_words = 0u;

    if (    (task == NULL)
         || (sp == NULL))
    {
        return 0u;
    }

    if (    (sp < low)
         || (sp > top))
    {
        task_fault_set(SRTOS_TASK_FAULT_STACK_OVERFLOW, task, sp, 0u);
        return 0u;
    }

    used_words = (uint32_t)(top - sp);

    if (    (used_words == 0u)
         || (task_context_alloc(task, used_words) == 0u))
    {
        g_srtos_fault_debug.task.task_context_save_fail_count++;
        g_srtos_fault_debug.task.task_context_required_words = used_words;
        task_debug_context_pool_update();
#if (SRTOS_TASK_CONTEXT_POOL_FULL_POLICY == SRTOS_TASK_CONTEXT_POOL_FAULT)
        task_fault_set(SRTOS_TASK_FAULT_CONTEXT_POOL_FULL, task, sp, used_words);
#endif
        return 0u;
    }

    task_stack_copy(task->p_snapshot, sp, used_words);
    task->snapshot_words = used_words;
    task->p_sp           = top - used_words;
    task->p_stack        = low;

    return 1u;
}

static uint32_t *task_stack_restore(reg_task_t *task)
{
    uint32_t *low = task_runtime_stack_low_get();
    uint32_t *top = task_runtime_stack_top_get();
    uint32_t *sp  = NULL;

    if (task == NULL)
    {
        return NULL;
    }

    if (task->state == (uint8_t)TASK_STACK_STATE_READY_NEW)
    {
        task_stack_prepare_initial(task);
        return task->p_sp;
    }

    if (    (task->p_snapshot == NULL)
         || (task->snapshot_words == 0u)
         || (task->snapshot_words > SRTOS_TASK_RUNTIME_STACK_WORDS))
    {
        task_fault_set(SRTOS_TASK_FAULT_CONTEXT_RESTORE_OVERFLOW, task, task->p_sp, task->snapshot_words);
        return NULL;
    }

    sp = top - task->snapshot_words;

    if (    (sp < low)
         || (sp > top))
    {
        task_fault_set(SRTOS_TASK_FAULT_CONTEXT_RESTORE_OVERFLOW, task, sp, task->snapshot_words);
        return NULL;
    }

    task_stack_copy(sp, task->p_snapshot, task->snapshot_words);
    task->p_sp    = sp;
    task->p_stack = task_runtime_stack_low_get();
    task_context_release(task);

    return sp;
}

static void task_slice_advance(void)
{
    const uint32_t elapsed = (uint32_t)(srtos_tick_count - task_last_switch_tick);
    /* Advance only whole global windows; a callback switch consumes no new slice. */
    task_last_switch_tick += (elapsed / SRTOS_TASK_SLICE_TICKS) * SRTOS_TASK_SLICE_TICKS;
}

static void task_debug_context_pool_update(void)
{
    g_srtos_fault_debug.task.task_context_pool_words = SRTOS_TASK_CONTEXT_POOL_WORDS;
    g_srtos_fault_debug.task.task_context_pool_used  = task_context_pool_used;
    g_srtos_fault_debug.task.task_context_pool_head  = task_context_pool_head;
    g_srtos_fault_debug.task.task_context_pool_tail  = task_context_pool_tail;
    g_srtos_fault_debug.task.task_fault_policy       = SRTOS_TASK_CONTEXT_POOL_FULL_POLICY;
}

static uint32_t task_stack_free_words_get(const reg_task_t *task)
{
    uint32_t free_words = 0u;

    if (task == NULL)
    {
        return 0u;
    }

    while (    (free_words < SRTOS_TASK_RUNTIME_STACK_WORDS)
            && (task_runtime_stack[free_words] == TASK_STACK_FILL_WORD))
    {
        ++free_words;
    }

    return free_words;
}

static void srtos_task_ready_enqueue_unlocked(reg_task_t **first, reg_task_t **tail, reg_task_t *task)
{

    if (    (first == NULL)
         || (tail == NULL)
         || (task == NULL)
         || (task->is_ready != 0u))
    {
        return;
    }

    task->p_ready_next = NULL;
    task->is_ready     = 1u;

    if (*first == NULL)
    {
        *first = task;
        *tail  = task;
    }
    else
    {
        (*tail)->p_ready_next = task;
        *tail                 = task;
    }
}

static reg_task_t *srtos_task_ready_pop_unlocked(reg_task_t **first, reg_task_t **tail)
{
    reg_task_t *task = NULL;


    if (    (first == NULL)
         || (tail == NULL)
         || (*first == NULL))
    {
        return NULL;
    }

    task   = *first;
    *first = task->p_ready_next;

    if (*first == NULL)
    {
        *tail = NULL;
    }

    task->p_ready_next = NULL;
    task->is_ready     = 0u;

    return task;
}

static reg_task_t *task_stack_pick_next(void)
{
    reg_task_t *candidate = srtos_task_ready_pop_unlocked(&p_srtos_task_ready_first, &p_srtos_task_ready_tail);

    if (candidate != NULL)
    {
        candidate->is_running = 1u;
    }

    return candidate;
}

uint32_t srtos_task_scheduler_started(void)
{
    return (uint32_t)task_scheduler_started;
}

static uint32_t srtos_task_slice_elapsed(void)
{
    const uint32_t now = srtos_tick_count;
    uint32_t elapsed   = 0u;

    if ((uint32_t)(now - task_last_switch_tick) >= SRTOS_TASK_SLICE_TICKS)
    {
        elapsed = 1u;
    }

    return elapsed;
}

static void srtos_task_irq_exit_request(void)
{
    /* A tick can interrupt a context switch while the same global boundary is pending.
     * Let the active switch consume that boundary once instead of tail-chaining
     * a duplicate request while the task context is being saved or restored. */

    if (srtos_port_switch_active() != 0u)
    {
        return;
    }

    if (    (srtos_task_scheduler_started() != 0u) /* The shared-stack scheduler owns task context. */
         && (srtos_task_slice_elapsed() != 0u))    /* The running task has consumed its current time slice. */
    {
        const uint32_t irq_state = srtos_port_lock();
        const uint32_t elapsed = (uint32_t)(srtos_tick_count - task_last_switch_tick);

        if (    (elapsed >= SRTOS_TASK_SLICE_TICKS)
             && (p_task_current != NULL)
             && (p_task_current->state == (uint8_t)TASK_STACK_STATE_RUNNING)
             && (p_task_current->first_slice_pending != 0u))
        {
            p_task_current->first_slice_pending = 0u;
            /* Give a newly started job one boundary, but not two if IRQ service was delayed. */
            if ((elapsed - SRTOS_TASK_SLICE_TICKS) < SRTOS_TASK_SLICE_TICKS)
            {
                task_last_switch_tick += SRTOS_TASK_SLICE_TICKS;
                srtos_port_unlock(irq_state);
                return;
            }
        }
        if (elapsed >= SRTOS_TASK_SLICE_TICKS)
        {
            srtos_port_request_switch(); /* Switch after the tick handler returns. */
        }
        srtos_port_unlock(irq_state);
    }
}

void srtos_task_start_request(void)
{
    if (task_fault_active != 0u)
    {
        return;
    }

    task_last_switch_tick  = srtos_tick_count;
    task_scheduler_started = 1u;
    srtos_port_first_switch();
}

static void srtos_task_yield(void)
{
    if (    (task_scheduler_started != 0u)
         && (task_fault_active == 0u))
    {
        srtos_port_request_switch();
    }
}

uint32_t *srtos_task_switch_sp(uint32_t *sp)
{
    reg_task_t *next  = NULL;
    uint32_t *next_sp = NULL;

    if (task_scheduler_started == 0u)
    {
        return sp;
    }

    if (task_fault_active != 0u)
    {
        return sp;
    }

    task_slice_advance();

    srtos_task_tick();
    if (    (sp != NULL)
         && (p_task_current != NULL)
         && (p_task_current->state == (uint8_t)TASK_STACK_STATE_RUNNING)
         && (p_srtos_task_ready_first == NULL))
    {
        /* With no other eligible task, keep its live stack in place. */
        return sp;
    }

    if (    (sp != NULL)
         && (p_task_current != NULL))
    {
        if (p_task_current->state == (uint8_t)TASK_STACK_STATE_RUNNING)
        {
            if (task_stack_save(p_task_current, sp) == 0u)
            {
                return sp;
            }
            p_task_current->first_slice_pending = 0u;
            p_task_current->state      = (uint8_t)TASK_STACK_STATE_READY_OLD;
            p_task_current->is_running = 0u;
            reg_task_t **first         = &p_srtos_task_ready_first;
            reg_task_t **tail          = &p_srtos_task_ready_tail;

            srtos_task_ready_enqueue_unlocked(first, tail, p_task_current);
        }
        else
        {
            p_task_current->p_sp = sp;
        }
    }

    next = task_stack_pick_next();

    if (next != NULL)
    {
        next_sp = task_stack_restore(next);

        if (next_sp == NULL)
        {
            return sp;
        }

        next->state                   = (uint8_t)TASK_STACK_STATE_RUNNING;
        p_task_current                = next;
        g_srtos_fault_debug.task.task_sp = (uint32_t)(uintptr_t)next_sp;

        task_record_frame(next_sp);
        g_srtos_fault_debug.task.task_stack_base       = (uint32_t)(uintptr_t)next->p_stack;
        g_srtos_fault_debug.task.task_stack_words      = SRTOS_TASK_RUNTIME_STACK_WORDS;
        g_srtos_fault_debug.task.task_name             = (uint32_t)(uintptr_t)next->p_name;
        task_debug_context_pool_update();
        return next_sp;
    }

    if (    (sp != NULL)
         && (p_task_current != NULL))
    {
        return p_task_current->p_sp;
    }

    return sp;
}

static uint32_t srtos_task_start_ready_new_inline(void)
{
    /* A completed callback no longer owns live stack locals. Start the next
     * new callback on the same runtime stack and avoid a redundant context
     * save/restore cycle. Suspended callbacks remain on the snapshot path. */
    /* The fast path must not bypass an older suspended context. */

    if (    (p_srtos_task_ready_first == NULL)
         || (p_srtos_task_ready_first->state != (uint8_t)TASK_STACK_STATE_READY_NEW))
    {
        return 0u;
    }

    reg_task_t *next = srtos_task_ready_pop_unlocked(&p_srtos_task_ready_first, &p_srtos_task_ready_tail);

    next->is_running = 1u;
    next->state      = (uint8_t)TASK_STACK_STATE_RUNNING;
    p_task_current   = next;
    return 1u;
}

static void srtos_task_entry(void)
{
    for (;;)
    {
        if (    (p_task_current == NULL)
             || (p_task_current->state != (uint8_t)TASK_STACK_STATE_RUNNING))
        {
            srtos_task_yield();
            continue;
        }

        p_task_current->p_func();

        const uint32_t irq_state = srtos_port_lock();
        uint32_t started_inline = 0u;
        if (p_task_current != NULL)
        {
            p_task_current->state      = (uint8_t)TASK_STACK_STATE_SLEEPING;
            p_task_current->is_running = 0u;
        }

        srtos_task_tick();

        if (    (srtos_task_slice_elapsed() == 0u)
             && (srtos_task_start_ready_new_inline() != 0u))
        {
            started_inline = 1u;
        }
        srtos_port_unlock(irq_state);

        if (started_inline != 0u)
        {
            continue;
        }
        srtos_task_yield();
    }
}

void srtos_run(void)
{
    srtos_task_tick();

    if (task_scheduler_started != 0u)
    {
        srtos_task_yield();
    }
    else if (p_srtos_task_ready_first != NULL)
    {
        srtos_port_start();
    }
}

static void task_insert(reg_task_t *task)
{
    task->time_last = srtos_tick_count;
    task->p_ready_next = NULL;
    task->is_ready = 0u;
    task->is_running = 0u;
    srtos_task_insert_init(task);

    reg_task_t **slot = &p_task_first;
    while ((*slot != NULL) && ((*slot)->t_period <= task->t_period))
    {
        slot = &(*slot)->next;
    }
    task->next = *slot;
    *slot = task;
}

static void init_insert(reg_init_t **slot, reg_init_t *init)
{
    while ((*slot != NULL) && ((*slot)->priority <= init->priority))
    {
        slot = &(*slot)->next;
    }
    init->next = *slot;
    *slot = init;
}

void srtos_init(void)
{
    reg_init_t *first_init = NULL;
    task_scheduler_ready = 0u;
    p_task_first = NULL;
    srtos_task_runtime_reset();

    for (const reg_srtos_entry_t *entry = SRTOS_REGISTRY_BEGIN; entry < SRTOS_REGISTRY_END; ++entry)
    {
        switch (entry->kind)
        {
        case SRTOS_ENTRY_INIT:
            init_insert(&first_init, entry->callback.init);
            break;
        case SRTOS_ENTRY_TASK:
            task_insert(entry->callback.task);
            break;
        }
    }

    for (reg_init_t *init = first_init; init != NULL; init = init->next)
    {
        if (init->p_func != NULL)
        {
            init->p_func();
        }
    }
    task_scheduler_ready = 1u;
}

static void task_activate_if_due(reg_task_t *task, uint32_t now)
{
    uint32_t elapsed = 0u;
    uint32_t irq_state = 0u;

    if (    (task == NULL)
         || (task->p_func == NULL)
         || (task->t_period == 0u))
    {
        return;
    }

    elapsed = (uint32_t)(now - task->time_last);

    if (elapsed < task->t_period)
    {
        return;
    }

    irq_state = srtos_port_lock();

    elapsed = (uint32_t)(now - task->time_last);
    (void)srtos_task_activate_if_due(task, elapsed);
    srtos_port_unlock(irq_state);
}

static void srtos_task_tick(void)
{
    const uint32_t now = srtos_tick_count;

    if (task_scheduler_ready == 0u)
    {
        return;
    }

    for (reg_task_t *task = p_task_first; task != NULL; task = task->next)
    {
        task_activate_if_due(task, now);
    }
}

static volatile uint32_t elapsed_ms; /* Millisecond time since initialization. */
static uint32_t sub_ms_ticks; /* Hardware ticks counted within the current millisecond. */

/** @brief Count each scheduler tick and update elapsed time in milliseconds. */
void srtos_tick_isr(void)
{
    ++srtos_tick_count;
    ++sub_ms_ticks;
    if (sub_ms_ticks == SRTOS_PORT_TICKS_PER_MS)
    {
        sub_ms_ticks = 0u;
        ++elapsed_ms;
    }
    srtos_task_irq_exit_request();
}

/** @brief Return elapsed milliseconds modulo 2^32. */
uint32_t srtos_elapsed_ms(void)
{
    return elapsed_ms;
}
