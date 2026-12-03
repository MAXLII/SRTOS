// SPDX-License-Identifier: MIT
/**
 * @file main.c
 * @brief Start SRTOS on the selected Cortex-M device.
 */
#include "systick.h"
#include "srtos.h"

/**
 * @brief Initialize SRTOS after the device startup, then run dispatch from the main stack.
 * @return Not reached during normal operation.
 */
int main(void)
{
    systick_config();
    srtos_init();

    for (;;)
    {
        srtos_run();
    }
}
