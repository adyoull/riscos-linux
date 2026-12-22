/* A Wimp task that computes for several seconds without polling (see ../proxy.sh). Run as a Linux
   process, the loader's proxy gives the desktop to other tasks meanwhile; run in qemu's process it starves them. */
#include <stdio.h>
#include <stdint.h>
#include <swis.h>

int main (void)
{
  int msgs[1] = { 0 };
  uint32_t ver = 0, task = 0, blk[64], reason = 0;
  if (_swix (Wimp_Initialise, _INR (0, 3) | _OUT (1), 310, 0x4B534154, "proxy hog", msgs, &task))
    return 1;
  _swix (Wimp_Poll, _INR (0, 1) | _OUT (0), 0, blk, &reason);
  volatile unsigned long x = 0;
  for (unsigned long i = 0; i < 2500000000ul; i++)	/* about 4 seconds, no SWIs */
    x += i * 3;
  for (int i = 0; i < 3; i++)
    _swix (Wimp_Poll, _INR (0, 1) | _OUT (0), 0, blk, &reason);
  _swix (Wimp_CloseDown, _INR (0, 1), task, 0x4B534154);
  (void) ver;
  return 0;
}
