/* x86mod.h: writing a RISC OS module in x86-64 code that runs natively (see ../README.md).
 *
 * A module is a normal RISC OS relocatable module (type &FFA, RMLoad it) made by mkx86mod.py from
 * your x86-64 ELF and a small JSON description. RISC OS calls the module's entry points (initialisation,
 * finalisation, service calls, SWIs, commands) as it calls any module's; each is passed to your
 * handlers (below) on the module's own stack.
 *
 * You write the handlers, as for a CMunge module (the same prototypes as RISC OS 64's: see
 * ../../docs/abi-x86_64.md). Each is optional: leave out what the module doesn't have. pw points to
 * a word of the module's own, zero at first, for its workspace pointer. A handler returns NULL, or an
 * error block (in memory that stays: static) to give RISC OS an error.
 *   Mod_Init (tail, podule_base, pw)      the command tail RMLoad gave
 *   Mod_Final (fatal, podule_base, pw)    an error refuses the RMKill
 *   Mod_Service (number, r, pw)           only the numbers in the description; r->r[1] = 0 claims it
 *   SWI_Call (offset, r, pw)              offset in the chunk; r->r[0] .. r[9] in and out;
 *                                         X86MOD_BAD_SWI if the module has no such SWI
 *   Mod_Command (arg_string, argc, number, pw)   number: its place in the description's "commands"
 *   Mod_Vector (vector, r, pw)            only the vectors in the description ("vectors"), claimed once the
 *                                         module is initialised, released before it is finalised.  r->r[0] .. r[9]
 *                                         are the caller's registers, in and out.  Return X86MOD_VECTOR_CLAIM to
 *                                         end the call, X86MOD_VECTOR_PASSON to hand it to the next claimant (the
 *                                         registers as you leave them), or an error block (static) to end it with
 *                                         V set and r0 pointing at the error.  The caller's flags are kept for
 *                                         a pass on.  A vector can be called from anywhere RISC OS makes the call;
 *                                         handle only ones made in SVC mode with interrupts on (not IRQ routines).
 * They run like a signal handler: no blocking, and the C library isn't there (this is freestanding: use
 * rox_swi for RISC OS calls). The module has its own stack (128K) and the memory of its image.
 *
 * Copyright (c) 2026 Andrew Youll. MIT licence (see LICENSE).
 */
#ifndef X86MOD_H
#define X86MOD_H
#include "rox.h"

typedef struct { uint32_t errnum; char errmess[252]; } _kernel_oserror;
typedef struct { int32_t r[10]; } _kernel_swi_regs;

/* what SWI_Call returns for a SWI it hasn't got */
#define X86MOD_BAD_SWI ((_kernel_oserror *) (uintptr_t) -1)

_kernel_oserror *Mod_Init (const char *tail, int podule_base, void *pw);
_kernel_oserror *Mod_Final (int fatal, int podule_base, void *pw);
void Mod_Service (int service_number, _kernel_swi_regs *r, void *pw);
_kernel_oserror *SWI_Call (int number, _kernel_swi_regs *r, void *pw);
_kernel_oserror *Mod_Command (const char *arg_string, int argc, int number, void *pw);
int Mod_Vector (int vector, _kernel_swi_regs *r, void *pw);

#define X86MOD_VECTOR_CLAIM 0
#define X86MOD_VECTOR_PASSON 1
/* an error block as Mod_Vector's result */
#define X86MOD_VECTOR_ERROR(e) ((int) (uint32_t) (uintptr_t) (e))

/* (for the runtime and the ARM shim: what the entry point was) */
enum { X86MOD_INIT = 0, X86MOD_FINAL = 1, X86MOD_SERVICE = 2, X86MOD_SWI = 3, X86MOD_COMMAND = 4,
       X86MOD_VECTOR = 0x100 /* + the vector number */ };

/* a few C library functions a compiler may call, and some helpers (runtime/x86mod.c) */
void *memcpy (void *, const void *, size_t);
void *memset (void *, int, size_t);
size_t strlen (const char *);
int strcmp (const char *, const char *);
#endif
