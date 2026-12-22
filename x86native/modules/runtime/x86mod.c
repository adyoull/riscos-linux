/* The entry point of an x86-64 module: RISC OS (through the module's ARM shim and NativeSupport_X86Call)
   calls x86mod_entry(reason, regs, 0, 0, gate), nested on the module's own stack.
   Copyright (c) 2026 Andrew Youll. MIT licence (see LICENSE). */
#include "x86mod.h"

struct rox_gate *rox_gate;

/* the handlers a module leaves out */
__attribute__ ((weak)) _kernel_oserror *
Mod_Init (const char *tail, int podule_base, void *pw)
{
  (void) tail; (void) podule_base; (void) pw;
  return NULL;
}

__attribute__ ((weak)) _kernel_oserror *
Mod_Final (int fatal, int podule_base, void *pw)
{
  (void) fatal; (void) podule_base; (void) pw;
  return NULL;
}

__attribute__ ((weak)) void
Mod_Service (int service_number, _kernel_swi_regs *r, void *pw)
{
  (void) service_number; (void) r; (void) pw;
}

__attribute__ ((weak)) _kernel_oserror *
SWI_Call (int number, _kernel_swi_regs *r, void *pw)
{
  (void) number; (void) r; (void) pw;
  return X86MOD_BAD_SWI;
}

__attribute__ ((weak)) _kernel_oserror *
Mod_Command (const char *arg_string, int argc, int number, void *pw)
{
  (void) arg_string; (void) argc; (void) number; (void) pw;
  return NULL;
}

__attribute__ ((weak)) int
Mod_Vector (int vector, _kernel_swi_regs *r, void *pw)
{
  (void) vector; (void) r; (void) pw;
  return X86MOD_VECTOR_PASSON;
}

/* the module's "private word" (the ARM one holds the shim's workspace): 8 bytes, so that a
   -m64 module can keep a pointer in it */
static uint64_t private_word;

static _kernel_oserror no_such_swi = { 0x1E6, "SWI value out of range for this module" };

/* regs: r0-r12 as the module's entry point was called */
uint32_t
x86mod_entry (uint32_t reason, uint32_t *regs, uint32_t unused1, uint32_t unused2, uint32_t gate)
{
  (void) unused1;
  (void) unused2;
  rox_gate = (struct rox_gate *) (uintptr_t) gate;
  _kernel_swi_regs *r = (_kernel_swi_regs *) regs;
  void *pw = &private_word;
  _kernel_oserror *e = NULL;
  if (reason >= X86MOD_VECTOR)
    return (uint32_t) Mod_Vector ((int) (reason - X86MOD_VECTOR), r, pw);
  switch (reason)
    {
    case X86MOD_INIT:
      e = Mod_Init ((const char *) (uintptr_t) regs[10], (int) regs[11], pw);
      break;
    case X86MOD_FINAL:
      e = Mod_Final ((int) regs[10], (int) regs[11], pw);
      break;
    case X86MOD_SERVICE:
      Mod_Service ((int) regs[1], r, pw);
      break;
    case X86MOD_SWI:
      e = SWI_Call ((int) regs[11], r, pw);
      if (e == X86MOD_BAD_SWI)
	e = &no_such_swi;
      break;
    default:
      e = Mod_Command ((const char *) (uintptr_t) regs[0], (int) regs[1], (int) (reason - X86MOD_COMMAND), pw);
      break;
    }
  return ROX_ADDR (e);
}

void *
memcpy (void *d, const void *s, size_t n)
{
  unsigned char *dd = d;
  const unsigned char *ss = s;
  while (n--)
    *dd++ = *ss++;
  return d;
}

void *
memset (void *d, int c, size_t n)
{
  unsigned char *dd = d;
  while (n--)
    *dd++ = (unsigned char) c;
  return d;
}

size_t
strlen (const char *s)
{
  size_t n = 0;
  while (s[n])
    n++;
  return n;
}

int
strcmp (const char *a, const char *b)
{
  while (*a && *a == *b)
    a++, b++;
  return (unsigned char) *a - (unsigned char) *b;
}
