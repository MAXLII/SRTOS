/* SPDX-License-Identifier: MIT */
.syntax unified
.thumb

/* CMSIS v1.30 declares these APIs but its C implementation uses legacy naked
 * function syntax rejected by ArmClang. Provide just the required CMSIS ABI. */
.section .text.__get_PRIMASK,"ax",%progbits
.global __get_PRIMASK
.type __get_PRIMASK,%function
.thumb_func
/** @brief Return the current PRIMASK value in r0. */
__get_PRIMASK:
    mrs r0, primask
    bx lr
.size __get_PRIMASK, .-__get_PRIMASK

.section .text.__set_PRIMASK,"ax",%progbits
.global __set_PRIMASK
.type __set_PRIMASK,%function
.thumb_func
/** @brief Set PRIMASK from the value in r0. */
__set_PRIMASK:
    msr primask, r0
    bx lr
.size __set_PRIMASK, .-__set_PRIMASK

/* The legacy CMSIS wrapper also declares the stack-pointer accessors. */
.section .text.__get_MSP,"ax",%progbits
.global __get_MSP
.type __get_MSP,%function
.thumb_func
/** @brief Return the main stack pointer in r0 for fault capture. */
__get_MSP:
    mrs r0, msp
    bx lr
.size __get_MSP, .-__get_MSP

.section .text.__get_PSP,"ax",%progbits
.global __get_PSP
.type __get_PSP,%function
.thumb_func
/** @brief Return the process stack pointer in r0 for fault capture. */
__get_PSP:
    mrs r0, psp
    bx lr
.size __get_PSP, .-__get_PSP
