/* A native x86-64 program that uses the X86Test module (an x86-64 module, loaded by the script): its SWIs,
   including one where the module itself makes SWIs, and a service call. So an x86 context calls RISC OS,
   which calls into another (the module's), which calls RISC OS again: nesting. */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <kernel.h>
#include <swis.h>

#define X86Test_Add  0x5AF80
#define X86Test_Info 0x5AF81
#define X86Test_Echo 0x5AF82
#define X86Test_Crash 0x5AF83

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf ("FAIL: " __VA_ARGS__); printf ("\n"); } } while (0)

int main (int argc, char **argv)
{
  (void) argv;
  if (argc > 1)		/* after RMKill: the module must have let go of UserV, so nobody claims the call */
    {
      uint32_t v[5] = { 1, 7, 0, 0, 0 };
      _kernel_oserror *e = _swix (OS_CallAVector, _INR (0, 4) | _IN (9) | _OUTR (0, 4), 1, 7, 0, 0, 0, 0,
				  &v[0], &v[1], &v[2], &v[3], &v[4]);
      printf (e == NULL && v[1] == 7 ? "VECTOR-RELEASED\n" : "VECTOR-STILL-CLAIMED\n");
      return 0;
    }
  uint32_t r0 = 0, r1 = 0, r2 = 0;
  _kernel_oserror *e;

  e = _swix (X86Test_Add, _INR (0, 1) | _OUT (0), 40, 2, &r0);
  CHECK (e == NULL && r0 == 42, "Add: %s, r0 = %u (expect 42)", e ? e->errmess : "ok", (unsigned) r0);
  e = _swix (X86Test_Add, _INR (0, 1) | _OUT (0), 0xfffffff0u, 0x20, &r0);
  CHECK (e == NULL && r0 == 0x10, "Add wraps: %x", (unsigned) r0);
  for (int i = 0; i < 2000; i++)
    {
      _swix (X86Test_Add, _INR (0, 1) | _OUT (0), i, 1, &r0);
      if (r0 != (uint32_t) i + 1) { CHECK (0, "Add %d gave %u", i, (unsigned) r0); break; }
    }
  e = _swix (X86Test_Info, _OUT (0) | _OUT (1) | _OUT (2), &r0, &r1, &r2);
  CHECK (e == NULL && r0 > 2000 && r1 != 0, "Info: calls %u, address %x", (unsigned) r0, (unsigned) r1);
  uint32_t before = r2;

  /* the module makes SWIs (OS_ReadMonotonicTime, OS_Write0) while this program is parked in this SWI */
  printf ("echo: ");
  fflush (stdout);
  e = _swix (X86Test_Echo, _IN (0) | _OUT (0), "[written by the module]", &r0);
  printf ("\n");
  CHECK (e == NULL && r0 != 0, "Echo: %s", e ? e->errmess : "no time");

  /* a service call: OS_ServiceCall with a private service number, which the module counts */
  e = _swix (OS_ServiceCall, _INR (1, 1), 0x5AF80);
  CHECK (e == NULL, "OS_ServiceCall: %s", e ? e->errmess : "");
  _swix (X86Test_Info, _OUT (2), &r2);
  CHECK (r2 == before + 1, "service call counted: %u then %u", (unsigned) before, (unsigned) r2);

  /* a fault in the module's code: the SWI returns an error, again and again (a frame left behind by
     each would stop the module taking calls after a few), and the module works after it */
  for (int i = 0; i < 12; i++)
    {
      e = _swix (X86Test_Crash, 0);
      if (e == NULL) { CHECK (0, "Crash %d: no error", i); break; }
      if (i == 0)
	printf ("(crash: %s)\n", e->errmess);
    }
  e = _swix (X86Test_Add, _INR (0, 1) | _OUT (0), 20, 22, &r0);
  CHECK (e == NULL && r0 == 42, "Add after the faults: %s %u", e ? e->errmess : "ok", (unsigned) r0);

  /* an unknown SWI of the module's chunk: an error comes back, not a crash */
  e = _swix (0x5AF84, 0);
  CHECK (e != NULL, "an unknown SWI should be an error");
  /* the error is an error: its message */
  if (e)
    printf ("(unknown SWI: %s)\n", e->errmess);

  /* the module's vector (UserV, claimed by the module): claiming, passing on, an error, nesting */
  {
    uint32_t v[5];
    int fl;
    #define CALLV(a0, a1, a3) (v[0] = (a0), v[1] = (a1), v[2] = 0, v[3] = (a3), v[4] = 0, \
      _swix (OS_CallAVector, _INR (0, 4) | _IN (9) | _OUTR (0, 4), v[0], v[1], v[2], v[3], v[4], 0, \
	     &v[0], &v[1], &v[2], &v[3], &v[4]))
    e = CALLV (1, 7, 0);
    CHECK (e == NULL && v[1] == 101, "vector claim: %s r1 = %u (expect 101)", e ? e->errmess : "ok", (unsigned) v[1]);
    e = CALLV (2, 7, 5);
    CHECK (e == NULL && v[1] == 7 && v[3] == 6, "vector pass on: r1 = %u r3 = %u (expect 7, 6)", (unsigned) v[1], (unsigned) v[3]);
    e = CALLV (3, 7, 0);
    CHECK (e != NULL && e->errnum == 0x5AF81, "vector error: %s", e ? e->errmess : "none");
    e = CALLV (4, 0, 0);
    CHECK (e == NULL && v[1] == 101040, "vector nested: r1 = %u (expect 101040)", (unsigned) v[1]);
    for (fl = 0; fl < 500; fl++)
      {
	e = CALLV (1, 0, 0);
	if (e != NULL || v[1] != 101) { CHECK (0, "vector call %d failed", fl); break; }
      }
  }

  printf (fails ? "FAILED\n" : "PASS\n");
  return fails != 0;
}
