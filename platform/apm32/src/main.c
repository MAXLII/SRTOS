// SPDX-License-Identifier: MIT
/**
 * @file main.c
 * @brief Start SRTOS on the selected Cortex-M device.
 */
#include "apm32f402_403.h"
#include "srtos.h"
#include "system_apm32f402_403.h"

/**
 * @brief Enter the platform, initialize SRTOS, then run dispatch from the main stack.
 * @return Not reached during normal operation.
 */
int main(void)
{
    SystemCoreClockUpdate(); /* Refresh the core clock used for the 1 ms reload. */
    const uint32_t reload_ticks = SystemCoreClock / 1000u / SRTOS_PORT_TICKS_PER_MS;
    NVIC_SetPriority(PendSV_IRQn, (1u << __NVIC_PRIO_BITS) - 1u);
    if (SysTick_Config(reload_ticks) != 0u)
    {
        /* An invalid reload value prevents the scheduler from starting. */
        for (;;)
        {
        }
    }

    NVIC_SetPriority(SysTick_IRQn, 0u);

    srtos_init();

    for (;;)
    {
        srtos_run();
    }
}
