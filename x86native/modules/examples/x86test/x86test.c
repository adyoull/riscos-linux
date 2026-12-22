/* X86Test: a RISC OS module written in x86-64 code (the test of modules/).
     SWI X86Test_Add   (&5AF80)  r0 = r0 + r1
     SWI X86Test_Info  (&5AF81)  r0 = the module's number (what its context is called), r1 = its address
                                 (the module's own code), r2 = how many service calls 0x5AF80 it has seen
     SWI X86Test_Echo  (&5AF82)  calls OS_ReadMonotonicTime and OS_Write0 for the string in r0 from inside
                                 the module (the module making SWIs), then returns the time in r0
     SWI X86Test_Crash (&5AF83)  writes to address 0 (a fault in module code: an error comes back)
     *X86TestHello, *X86TestSum <a> <b>
   Service call &5AF80 (a private number, from OS_ServiceCall) is counted. */
#include "x86mod.h"

static uint32_t services_seen;
static uint32_t calls;

static void
say (const char *s)
{
  uint32_t r[10] = { ROX_ADDR (s) };
  rox_swi (OS_Write0, r);
}

/* decimal or &hex to a number, from a command's argument string, advancing p */
static uint32_t
number (const char **pp)
{
  const char *p = *pp;
  while (*p == ' ')
    p++;
  uint32_t v = 0;
  if (*p == '&')
    {
      for (p++; (*p >= '0' && *p <= '9') || (*p >= 'a' && *p <= 'f') || (*p >= 'A' && *p <= 'F'); p++)
	v = v * 16 + (*p <= '9' ? *p - '0' : (*p | 0x20) - 'a' + 10);
    }
  else
    for (; *p >= '0' && *p <= '9'; p++)
      v = v * 10 + (*p - '0');
  *pp = p;
  return v;
}

static void
put_number (uint32_t v)
{
  char b[12];
  int n = 0;
  do
    b[n++] = '0' + v % 10;
  while ((v /= 10) != 0);
  char o[13];
  int i = 0;
  while (n)
    o[i++] = b[--n];
  o[i] = 0;
  say (o);
}

_kernel_oserror *
Mod_Init (const char *tail, int podule_base, void *pw)
{
  (void) tail; (void) podule_base;
  *(uint32_t **) pw = &calls;	/* the "workspace" */
  calls++;
  return NULL;
}

void
Mod_Service (int service_number, _kernel_swi_regs *r, void *pw)
{
  (void) r; (void) pw;
  calls++;
  if (service_number == 0x5AF80)
    services_seen++;		/* not claimed: r->r[1] is left as it is */
}

_kernel_oserror *
SWI_Call (int number, _kernel_swi_regs *r, void *pw)
{
  (**(uint32_t **) pw)++;
  switch (number)
    {
    case 0:
      r->r[0] += r->r[1];
      return NULL;
    case 1:
      r->r[0] = calls;
      r->r[1] = ROX_ADDR (&SWI_Call);
      r->r[2] = services_seen;
      return NULL;
    case 2:
      {
	uint32_t t[10] = { 0 };
	rox_swi (OS_ReadMonotonicTime, t);
	say ((const char *) (uintptr_t) (uint32_t) r->r[0]);
	r->r[0] = t[0];
	return NULL;
      }
    case 3:
      *(volatile uint32_t *) 0 = 1;		/* a fault in the module */
      return NULL;
    }
  return X86MOD_BAD_SWI;
}

/* UserV (vector 0), called with OS_CallAVector and r9 = 0: r0 = 1 claims with r1 = 101; r0 = 2 passes on
   with r3 incremented (the flags are kept); r0 = 3 claims with an error; r0 = 4 calls the vector again from inside
   itself (r0 = 1, r3 = 40) and returns r1 = 1000 * what it got in r1 + what it got in r3; anything else passes on
   untouched.  Counted in the SWI's calls. */
static _kernel_oserror vector_refused = { 0x5AF81, "X86Test refused" };

int
Mod_Vector (int vector, _kernel_swi_regs *r, void *pw)
{
  (void) pw;
  calls++;
  if (vector != 0 || r->r[9] != 0)
    return X86MOD_VECTOR_PASSON;
  switch (r->r[0])
    {
    case 1:
      r->r[1] = 101;
      return X86MOD_VECTOR_CLAIM;
    case 2:
      r->r[3]++;
      return X86MOD_VECTOR_PASSON;
    case 3:
      return X86MOD_VECTOR_ERROR (&vector_refused);
    case 4:
      {
	uint32_t t[10] = { 1, 0, 0, 40, 0, 0, 0, 0, 0, 0 };
	uint32_t err = rox_swi (0x20000 | 0x34 /* OS_CallAVector */, t);
	r->r[1] = err ? -1 : (int32_t) (t[1] * 1000 + t[3]);
	return X86MOD_VECTOR_CLAIM;
      }
    }
  return X86MOD_VECTOR_PASSON;
}

_kernel_oserror *
Mod_Command (const char *arg_string, int argc, int number_, void *pw)
{
  (void) argc; (void) pw;
  calls++;
  if (number_ == 0)
    say ("Hello from x86-64 code in a RISC OS module\n\r");
  else
    {
      const char *p = arg_string;
      uint32_t a = number (&p), b = number (&p);
      put_number (a + b);
      say ("\n\r");
    }
  return NULL;
}
