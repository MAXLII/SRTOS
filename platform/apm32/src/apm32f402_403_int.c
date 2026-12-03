#include "apm32f402_403.h"
#include "srtos_irq.h"

#include <string.h>

#define INITIAL_XPSR 0x01000000u
#define INITIAL_EXC_RETURN 0xFFFFFFFDu

/** @brief Advance the tick from the device vector table. */
void SysTick_Handler(void);
/** @brief Start the scheduler from supervisor-call exception context. */
void SVC_Handler(void);
/** @brief Transfer task context after exception return. */
void PendSV_Handler(void);
/** @brief Capture a HardFault exception. */
void HardFault_Handler(void);
/** @brief Stop after a MemManage exception. */
void MemManage_Handler(void);
/** @brief Stop after a BusFault exception. */
void BusFault_Handler(void);
/** @brief Stop after a UsageFault exception. */
void UsageFault_Handler(void);


void SysTick_Handler(void)
{
    srtos_tick_isr();
}

void SVC_Handler(void)
{
    srtos_task_start_request();
}

void __attribute__((naked)) PendSV_Handler(void)
{
#if defined(__FPU_USED) && (__FPU_USED == 1U)
    __ASM volatile("push {r0, lr}                     \n"
                   "bl srtos_task_scheduler_started \n"
                   "cmp r0, #0                        \n"
                   "beq 1f                            \n"
                   "ldr lr, [sp, #4]                  \n"
                   "tst lr, #0x04                     \n"
                   "beq 2f                            \n"
                   "mrs r0, psp                       \n"
                   "cbz r0, 2f                        \n"
                   "tst lr, #0x10                     \n"
                   "it eq                             \n"
                   "vstmdbeq r0!, {s16-s31}           \n"
                   "stmdb r0!, {r4-r11, lr}           \n"
                   "b 3f                              \n"
                   "2:                                \n"
                   "movs r0, #0                       \n"
                   "3:                                \n"
                   "bl srtos_task_switch_sp         \n"
                   "cbz r0, 1f                        \n"
                   "ldmia r0!, {r4-r11, lr}           \n"
                   "tst lr, #0x10                     \n"
                   "it eq                             \n"
                   "vldmiaeq r0!, {s16-s31}           \n"
                   "msr psp, r0                       \n"
                   "add sp, sp, #8                    \n"
                   "bx lr                             \n"
                   "1:                                \n"
                   "pop {r0, r1}                      \n"
                   "bx r1                             \n");
#else
    __ASM volatile("push {r0, lr}                     \n"
                   "bl srtos_task_scheduler_started \n"
                   "cmp r0, #0                        \n"
                   "beq 1f                            \n"
                   "ldr lr, [sp, #4]                  \n"
                   "tst lr, #0x04                     \n"
                   "beq 2f                            \n"
                   "mrs r0, psp                       \n"
                   "cbz r0, 2f                        \n"
                   "stmdb r0!, {r4-r11, lr}           \n"
                   "b 3f                              \n"
                   "2:                                \n"
                   "movs r0, #0                       \n"
                   "3:                                \n"
                   "bl srtos_task_switch_sp         \n"
                   "cbz r0, 1f                        \n"
                   "ldmia r0!, {r4-r11, lr}           \n"
                   "msr psp, r0                       \n"
                   "add sp, sp, #8                    \n"
                   "bx lr                             \n"
                   "1:                                \n"
                   "pop {r0, r1}                      \n"
                   "bx r1                             \n");
#endif
}

void __attribute__((naked)) HardFault_Handler(void)
{
    __ASM volatile("mrs r0, msp                       \n"
                   "mrs r1, psp                       \n"
                   "mov r2, lr                        \n"
                   "bl srtos_irq_record_fault          \n"
                   "1: b 1b                           \n");
}

void srtos_port_capture_fault(volatile srtos_port_fault_regs_t *regs, uint32_t msp, uint32_t psp, uint32_t exc_return)
{
    const uint32_t *stack = (const uint32_t *)(((exc_return & 4u) != 0u) ? psp : msp);

    regs->cfsr       = SCB->CFSR;
    regs->hfsr       = SCB->HFSR;
    regs->bfar       = SCB->BFAR;
    regs->mmfar      = SCB->MMFAR;
    regs->exc_return = exc_return;
    regs->msp        = msp;
    regs->psp        = psp;

    if (stack != NULL)
    {
        /* MSP or PSP points to R0 in both basic and extended frames. */
        regs->stacked_lr   = stack[5];
        regs->stacked_pc   = stack[6];
        regs->stacked_xpsr = stack[7];
    }
}

void MemManage_Handler(void)
{
    while (1)
    {
    }
}

void BusFault_Handler(void)
{
    while (1)
    {
    }
}

void UsageFault_Handler(void)
{
    while (1)
    {
    }
}

uint32_t srtos_port_lock(void)
{
    uint32_t primask = __get_PRIMASK();
    __disable_irq();
    __DSB();
    __ISB();
    return primask;
}

void srtos_port_unlock(uint32_t primask)
{
    __set_PRIMASK(primask);
    __DSB();
    __ISB();
}

uint32_t srtos_port_switch_active(void)
{
    return (SCB->SHCSR & SCB_SHCSR_PENDSVACT_Msk) != 0u;
}

void srtos_port_request_switch(void)
{
    SCB->ICSR = SCB_ICSR_PENDSVSET_Msk;
    __DSB();
    __ISB();
}

void srtos_port_start(void)
{
    __ASM volatile("svc 0");
}

void srtos_port_first_switch(void)
{
#if defined(__FPU_PRESENT) && (__FPU_PRESENT == 1U)
    FPU->FPCCR &= ~FPU_FPCCR_LSPEN_Msk;
#endif
    srtos_port_request_switch();
}

_Noreturn void srtos_port_fault(void)
{
    __disable_irq();
    for (;;)
    {
    }
}

uint32_t *srtos_port_make_frame(uint32_t *top, void (*entry)(void))
{
    /* PendSV restores R4-R11 and EXC_RETURN before the basic exception frame. */
    uint32_t *hardware = top - 8;
    uint32_t *sp = hardware - 9;
    (void)memset(sp, 0, 17u * sizeof(*sp));
    sp[8] = INITIAL_EXC_RETURN;
    hardware[5] = INITIAL_EXC_RETURN;
    hardware[6] = (uint32_t)(uintptr_t)entry | 1u;
    hardware[7] = INITIAL_XPSR;
    return sp;
}

uint32_t srtos_port_read_frame(const uint32_t *sp, uint32_t available_words,
                               volatile uint32_t *pc, volatile uint32_t *status)
{
    uint32_t offset = 9u; /* PendSV saves R4-R11 and EXC_RETURN. */
    if ((sp == NULL) || (available_words < offset + 8u))
    {
        return 0u;
    }
    if ((sp[8] & 0x10u) == 0u)
    {
#if defined(__FPU_USED) && (__FPU_USED == 1U)
        offset += 16u; /* PendSV saves S16-S31 below the hardware frame. */
        if (available_words < offset + 8u + 18u)
        {
            return 0u; /* The hardware FP extension follows xPSR. */
        }
#else
        return 0u;
#endif
    }
    const uint32_t saved_pc = sp[offset + 6u];
    const uint32_t saved_status = sp[offset + 7u];
    *pc = saved_pc;
    *status = saved_status;
    return (saved_pc != 0u) && ((saved_status & INITIAL_XPSR) != 0u);
}
