/* SPDX-License-Identifier: MIT */
/** @file srtos_irq.h
 *  @brief Interface between the kernel and the board's exception handlers.
 */
#ifndef SRTOS_IRQ_H
#define SRTOS_IRQ_H

#include <stdint.h>

/** @brief Record the CPU state from the HardFault exception handler. */
void srtos_irq_record_fault(uint32_t msp, uint32_t psp, uint32_t exc_return);
/** @brief Account for one scheduler tick. */
void srtos_tick_isr(void);
/** @brief Request the first task switch from the SVC handler. */
void srtos_task_start_request(void);
/** @brief Return nonzero once the scheduler has started. */
uint32_t srtos_task_scheduler_started(void);
/** @brief Select the stack pointer to restore from PendSV. */
uint32_t *srtos_task_switch_sp(uint32_t *sp);

/* Board operations called by the kernel. */
typedef struct
{
    uint32_t cfsr;
    uint32_t hfsr;
    uint32_t bfar;
    uint32_t mmfar;
    uint32_t exc_return;
    uint32_t msp;
    uint32_t psp;
    uint32_t stacked_lr;
    uint32_t stacked_pc;
    uint32_t stacked_xpsr;
} srtos_port_fault_regs_t;
void srtos_port_capture_fault(volatile srtos_port_fault_regs_t *regs, uint32_t msp, uint32_t psp, uint32_t exc_return);

uint32_t srtos_port_lock(void);
void srtos_port_unlock(uint32_t primask);
uint32_t srtos_port_switch_active(void);
void srtos_port_request_switch(void);
void srtos_port_start(void);
void srtos_port_first_switch(void);
_Noreturn void srtos_port_fault(void);
uint32_t *srtos_port_make_frame(uint32_t *top, void (*entry)(void));
uint32_t srtos_port_read_frame(const uint32_t *sp, uint32_t available_words,
                               volatile uint32_t *pc, volatile uint32_t *status);

#endif /* SRTOS_IRQ_H */
