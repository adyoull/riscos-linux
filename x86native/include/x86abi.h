/* x86abi.h: how a binary says it is x86-64 RISC OS code. PROPOSED: nothing includes this yet.
 * See ../../docs/abi-x86_64.md. Only #defines, so C and assembler can both use it.
 *
 * Copyright (c) 2026 Andrew Youll. MIT licence (see LICENSE).
 */
#ifndef X86ABI_H
#define X86ABI_H

/* AIF header, address mode word. 32-bit RISC OS uses 26 and 32, Gerph's RISC OS 64 uses 64 (AArch64).
   Ours is the ELF machine number of x86-64 (62, &3E). */
#define X86ABI_AIF_ADDRESS_MODE_OFFSET	0x30
#define X86ABI_AIF_ADDRESS_MODE		62

/* Module header: Gerph's scheme, not our own. Bit 30 of the initialisation offset says "not ARM";
   bits 4-7 of the module feature flags then give the architecture (1 AArch64, 2 x86 64-bit).
   NOT for the modules mkx86mod.py makes now: those are ARM modules that load x86-64 code. */
#define X86ABI_MODULE_INIT_NOT_ARM	(1u << 30)
#define X86ABI_MODULE_ARCH_SHIFT	4
#define X86ABI_MODULE_ARCH_MASK		(0xfu << X86ABI_MODULE_ARCH_SHIFT)
#define X86ABI_MODULE_ARCH_X86_64	(2u << X86ABI_MODULE_ARCH_SHIFT)

#endif
