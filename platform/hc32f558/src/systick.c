/* SPDX-License-Identifier: MIT */
/**
 * @file systick.c
 * @brief Configure SysTick to drive the SRTOS scheduler.
 */
#include "srtos.h"
#include "systick.h"
#include "hc32f5xx.h"

/** @brief Set exception priorities and start the CMSIS SysTick time base. */
void systick_config(void)
{
    SystemCoreClockUpdate();
    const uint32_t reload_ticks = SystemCoreClock / 1000u / SRTOS_PORT_TICKS_PER_MS;

    if ((reload_ticks == 0u) || (SysTick_Config(reload_ticks) != 0u))
    {
        /* An invalid reload value prevents the scheduler from starting. */
        for (;;)
        {
        }
    }

    /* Give SysTick the highest priority and PendSV the lowest. */
    NVIC_SetPriority(SysTick_IRQn, 0u);
    NVIC_SetPriority(PendSV_IRQn, (1u << __NVIC_PRIO_BITS) - 1u);
}
