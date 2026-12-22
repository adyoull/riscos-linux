/* rox.h: the runtime for x86-64 programs that run natively in RISC OS on
 * Linux on an x86-64 machine (see README.md). Freestanding: no C library.
 * A program is ordinary x86-64 code (gcc -fPIE -pie -nostdlib) that
 * RISC OS starts like any program; it makes RISC OS calls (SWIs) through
 * rox_swi, which runs them in the emulated RISC OS and returns the results.
 *
 * Pointers given to SWIs are RISC OS addresses. The program's own memory
 * (code, data, bss, stack) is RISC OS memory, at its own addresses, so
 * pointers into it can be given as they are (on a machine where the guest
 * isn't at its own addresses, the loader refuses to run the program).
 *
 * Copyright (c) 2026 Andrew Youll. MIT licence (see LICENSE).
 */
#ifndef ROX_H
#define ROX_H
#include <stdint.h>
#include <stddef.h>

struct rox_gate {
  uint32_t abi;			/* 1 */
  uint32_t area;		/* the program's dynamic area (the loader removes it at exit) */
  uint64_t guest_base;		/* 0 */
  uint32_t (*swi)(uint32_t swi, uint32_t regs[10]);	/* 1 if V was set */
  uint64_t reserved[4];
  uint32_t pollword;		/* a Linux process's pollword */
  uint32_t flags;		/* N, Z, C, V (CPSR bits 31-28) after the last SWI */
};
extern struct rox_gate *rox_gate;

/* run a SWI (add 0x20000 to its number for the X form: an error comes back
   with V set, and r0 pointing to the error block, instead of stopping the
   program). regs is r0-r9 in and out. Returns 1 if the SWI set V. */
static inline uint32_t
rox_swi (uint32_t swi, uint32_t regs[10])
{
  return rox_gate->swi (swi, regs);
}

/* a pointer as a RISC OS address */
#define ROX_ADDR(p) ((uint32_t) (uintptr_t) (p))

enum {
  OS_WriteC = 0x00, OS_Write0 = 0x02, OS_NewLine = 0x03, OS_ReadC = 0x04,
  OS_GetEnv = 0x10, OS_Exit = 0x11, OS_ReadMonotonicTime = 0x42,
  OS_ConvertCardinal4 = 0xD8,
  Wimp_Initialise = 0x400C0, Wimp_CloseDown = 0x400DD, Wimp_Poll = 0x400C7,
  XFlag = 0x20000
};

static inline void
rox_write0 (const char *s)
{
  uint32_t r[10] = { ROX_ADDR (s) };
  rox_swi (OS_Write0, r);
}

/* ends the program (the loader frees its memory) */
static inline void __attribute__ ((noreturn))
rox_exit (int status)
{
  uint32_t r[10] = { 0, 0x58454241, (uint32_t) status };
  rox_swi (OS_Exit, r);
  for (;;)
    ;
}
#endif
