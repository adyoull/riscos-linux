/* Does Wimp_Initialise work where this runs (the job VM has no desktop)? Used to decide how the
   proxy test is run. */
#include <stdio.h>
#include <stdint.h>
#include <swis.h>

int main (void)
{
  int msgs[1] = { 0 };
  uint32_t ver = 0, task = 0;
  _kernel_oserror *e = _swix (Wimp_Initialise, _INR (0, 3) | _OUT (0) | _OUT (1), 310, 0x4B534154, "wimpinit test", msgs, &ver, &task);
  printf ("Wimp_Initialise: %s (version %u task %x)\n", e ? e->errmess : "ok", (unsigned) ver, (unsigned) task);
  if (!e)
    {
      uint32_t blk[64], reason = 99;
      e = _swix (Wimp_Poll, _INR (0, 1) | _OUT (0), 0, blk, &reason);
      printf ("Wimp_Poll: %s reason %u\n", e ? e->errmess : "ok", (unsigned) reason);
      _swix (Wimp_CloseDown, _INR (0, 1), task, 0x4B534154);
    }
  return 0;
}
