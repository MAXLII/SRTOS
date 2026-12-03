# SRTOS

SRTOS is a lightweight real-time kernel for Cortex-M. Applications register startup callbacks and periodic tasks with two macros.

~~~c
SRTOS_REG_INIT(10u, demo_init_first);
SRTOS_REG_TASK(1u, demo_task_first);
~~~

`SRTOS_REG_INIT` takes a signed 8-bit initialization order, with lower values running first. `SRTOS_REG_TASK` takes a period in milliseconds. In this example, the kernel runs `demo_init_first` during `srtos_init()` and schedules `demo_task_first` every millisecond.

## Scheduling and diagnostics

- The scheduler scans tasks in ascending period order. Equal periods preserve registration order; tasks already in the ready FIFO keep their positions.
- The default SysTick interval is **1 ms**. Specify task periods in milliseconds with `SRTOS_REG_TASK(period_ms, callback)`.
- A task callback has the signature `void callback(void)`. Returning completes the current activation.
- Tasks share one runtime stack (512 words, or 2 KiB, by default). A FIFO pool stores suspended task contexts (1,024 words, or 4 KiB, by default). The default policy stops on snapshot allocation failure. Build with `SRTOS_TASK_CONTEXT_POOL_FULL_POLICY=SRTOS_TASK_CONTEXT_POOL_KEEP_RUNNING` to defer a switch instead. A live stack outside its bounds remains fatal.
- On HardFault, the board records the fault status and the stacked LR, PC and xPSR. It selects MSP or PSP from the exception return value and supports both basic and floating-point exception frames.

## Execution rate and on-time rate

SRTOS is a lightweight RTOS without configurable task priorities or priority-based task preemption. A shorter period puts a newly due task ahead of longer-period tasks found in the same scan, but does not let it immediately preempt a task that is already running. Long callbacks and heavy interrupt load can therefore delay short-period tasks. A task that is still active is not started again.

`SRTOS_TASK_RESYNC_PERIODS` is a compile-time threshold in **periods of the task being scheduled**, not in SysTick ticks. The default is **2**. For a 10 ms task, the scheduler resynchronizes once 20 ms has elapsed since its last scheduled release. To use four periods, set `-DSRTOS_TASK_RESYNC_PERIODS=4u` at compile time.

- **Below the threshold:** When the scheduler admits a release, it advances the previous release time by one period. This preserves phase and allows delayed releases to be caught up one at a time; it does not queue duplicate activations of a busy task.
- **At or above the threshold:** The scheduler reanchors the release time to the current tick. Older missed releases are skipped, rather than replayed.

Measure both rates against the same set of planned releases: **execution rate** counts releases eventually completed, including late ones; **on-time rate** counts only releases completed by their deadlines. Count unexecuted releases in the denominator of both.

A larger threshold gives the scheduler more opportunity to recover delayed releases, but they may execute late or close together. A smaller threshold discards stale work sooner, at the cost of more skipped releases. Choose and validate the setting under the application's worst-case load, based on whether a late result is useful. This setting does not guarantee either rate. Use `srtos_elapsed_ms()` to measure elapsed time in milliseconds. Use an independently verified timing path for work that must meet a hard deadline.

## HC32F334 performance at the two-period threshold

An earlier SRTOS build was measured on an HC32F334KATI at 120 MHz with the same two-period resynchronization threshold used by default today. The task period, deadline and SysTick interval were all 1 ms. Each workload was measured at eight timer offsets, with 1 s of warm-up and 5 s of measurement per offset (40,000 planned releases per row).

| Workload | Completed | Skipped | Completed at or after 1 ms | On time / planned | Longest release-to-finish (µs) |
| --- | ---: | ---: | ---: | ---: | ---: |
| Idle | 40,000 | 0 | 0 | 100.00% | 16.467 |
| 30 kHz light interrupt | 40,000 | 0 | 0 | 100.00% | 18.192 |
| 30 kHz heavy interrupt | 40,000 | 0 | 0 | 100.00% | 62.142 |
| Heavy interrupt + 100 ms background task | 39,600 | 400 | 0 | 99.00% | 62.150 |

Under the combined load, the 30 kHz interrupt occupied 71.30% of CPU time and the background task completed 400 times. All 39,600 executed short tasks finished before the deadline. The remaining 400 planned releases were skipped and have no completion time.

## Build and port

GCC and Keil projects are provided for APM32, GD32E507, GD32G553C, GD32H759I, HC32F334, HC32F558 and STM32F103C8T6. Each MCU directory contains its own startup code, exception handlers and context-switch implementation.

Use `make` (or `mingw32-make` on Windows) inside `platform/<MCU>/gcc/`, with the GNU Arm Embedded compiler on `PATH`. Or open `platform/<MCU>/keil/srtos.uvprojx` using Keil with Arm Compiler 6. The same demo and kernel sources are used by both builds.

To build a single target, take `srtos/`, the selected `platform/<MCU>/` directory and your application sources (or `code/demo.c`). Each build selects its own `gcc/platform.h` or `keil/platform.h` through the include path. This header maps the linker registry bounds and specifies the board's minimum runtime stack size in words. The kernel and board interrupt source share the declarations in `srtos_irq.h`. The interrupt source includes its MCU device header directly.

For a new MCU, start from its working vendor demo. Keep its startup, clock setup and SysTick configuration. Add `srtos.c` to the build and keep the MCU exception and stack-frame bindings with the interrupt source. Call `srtos_init()` after board initialization and `srtos_run()` in the existing main loop. In the board's interrupt source, include `srtos_irq.h`, forward each scheduler tick to `srtos_tick_isr()` and implement the SVC, PendSV and task-frame operations for that MCU. Match the tick rate to `SRTOS_PORT_TICKS_PER_MS` (default 1). Retain the `srtos_registry` records in the board linker layout and map their bounds in `platform.h`.

The APM32 demo calls CMSIS `SysTick_Config()` in `main()`. The other six demos keep `systick_config()` in their board's `src/systick.c` with its declaration in `inc/systick.h`. Each starts the board time base before calling `srtos_init()`. The default tick is 1 ms.

The demo runs with GPIO, PWM and UART disabled. In a debugger, check that `demo_init_order` is `123` after startup. Watch `demo_task_calls` and `demo_task_last_ms` to follow the 1 ms, 10 ms and 100 ms tasks.

## Verification

| Test | Result |
| --- | --- |
| Build and link | All seven MCU targets passed with both GCC and Arm Compiler 6 (Keil). |
| Host kernel tests | 29/29 passed across the default and alternate configurations. |
| ARM instruction emulation | 123/123 checks passed using the linked firmware images. |
| HC32F334 hardware fault injection | 16/16 passed. Undefined instruction, divide-by-zero, MPU access violation and bus fault each escalated to HardFault. For each fault, the recorded LR, PC and xPSR matched the hardware stack on both MSP and PSP, with basic and floating-point frames. |
| HC32F334 hardware context switching | 2/2 PendSV save and restore checks passed. The basic and floating-point contexts occupied 17 and 51 words respectively, and both resumed at the expected instruction. |

## Repository layout

| Path | Purpose |
| --- | --- |
| `srtos/` | Scheduler, registration macros and application API |
| `platform/<MCU>/` | Toolchain-specific platform headers, vendor startup, exception handlers, clock and build settings |
| `code/demo.c` | Common hardware-independent demo |


See [LICENSE](LICENSE). Vendor code retains its original license notices.
