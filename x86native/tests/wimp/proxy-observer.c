/* The observer: a Wimp task (in qemu's own process) that starts the hog as a task, with X86Run$Linux set or
   not as asked, then polls for null events for 12 seconds and prints how many it got in each quarter second.
   While the hog computes, an observer that is being starved gets none. Usage: proxy-observer <the hog's command> <mode: linux or inprocess> <a file to create at the end>. */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <swis.h>

#define SECONDS 12

int main (int argc, char **argv)
{
  int msgs[1] = { 0 };
  uint32_t task = 0, blk[64], reason = 0, now = 0;
  if (_swix (Wimp_Initialise, _INR (0, 3) | _OUT (1), 310, 0x4B534154, "proxy observer", msgs, &task))
    {
      printf ("no Wimp\n");
      return 1;
    }
  int linux_mode = argc > 2 && !strcmp (argv[2], "linux");
  if (linux_mode)
    _swix (OS_SetVarVal, _INR (0, 4), "X86Run$Linux", "64", 2, 0, 4);
  _kernel_oserror *e = _swix (Wimp_StartTask, _IN (0), argv[1]);
  if (e)
    printf ("Wimp_StartTask: %s\n", e->errmess);
  if (linux_mode)
    {
      /* (the loader reads the variable as the task starts: give it a moment, then take it away) */
      uint32_t t0, t1;
      _swix (OS_ReadMonotonicTime, _OUT (0), &t0);
      do
	{
	  _swix (Wimp_Poll, _INR (0, 1) | _OUT (0), 0, blk, &reason);
	  _swix (OS_ReadMonotonicTime, _OUT (0), &t1);
	}
      while (t1 - t0 < 50);
      _swix (OS_SetVarVal, _INR (0, 4), "X86Run$Linux", 0, -1, 0, 0);
    }
  printf ("observer: polling\n");
  fflush (stdout);
  static unsigned bucket[SECONDS * 4 + 4];
  uint32_t start;
  _swix (OS_ReadMonotonicTime, _OUT (0), &start);
  for (;;)
    {
      _kernel_oserror *pe = _swix (Wimp_Poll, _INR (0, 1) | _OUT (0), 0, blk, &reason);
      if (pe)
	{
	  printf ("Wimp_Poll: %s\n", pe->errmess);
	  break;
	}
      _swix (OS_ReadMonotonicTime, _OUT (0), &now);
      uint32_t b = (now - start) / 25;
      if (b >= SECONDS * 4)
	break;
      if (reason == 0)
	bucket[b]++;
    }
  printf ("nulls per quarter second:");
  for (int i = 0; i < SECONDS * 4; i++)
    printf (" %u", bucket[i]);
  printf ("\n");
  fflush (stdout);
  _swix (Wimp_CloseDown, _INR (0, 1), task, 0x4B534154);
  if (argc > 3)				/* the test waits for this file */
    _swix (OS_File, _INR (0, 5), 11, argv[3], 0xFFD, 0, 0, 0);
  return 0;
}
