// SPDX-License-Identifier: MIT
/**
 * @file main.c
 * @brief Start SRTOS on the selected Cortex-M device.
 */
#include "systick.h"
#include "srtos.h"
#include "system_gd32h73x_75x.h"

/**
 * @brief Enter the platform, initialize SRTOS, then run dispatch from the main stack.
 * @return Not reached during normal operation.
 */
int main(void)
{
    SystemCoreClockUpdate(); /* Refresh the core clock used for the 1 ms reload. */
    systick_config();
    srtos_init();

    for (;;)
    {
        srtos_run();
    }
}
