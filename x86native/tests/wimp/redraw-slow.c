/* A Wimp task that computes in the middle of its redraw loop (see ../redraw.sh). The Wimp allows no Wimp_Poll between
   Wimp_RedrawWindow and the last Wimp_GetRectangle: run as a Linux process, the loader's proxy must not make one however
   long this takes, or Wimp_GetRectangle fails. Usage: redraw-slow <result file>. */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <swis.h>

#define REDRAWS 10

static void compute (uint32_t centiseconds)	/* without any SWI for most of it */
{
  uint32_t t0, t1;
  _swix (OS_ReadMonotonicTime, _OUT (0), &t0);
  volatile unsigned long x = 0;
  do
    {
      for (unsigned long i = 0; i < 20000000ul; i++)	/* some tens of ms */
	x += i * 3;
      _swix (OS_ReadMonotonicTime, _OUT (0), &t1);
    }
  while (t1 - t0 < centiseconds);
}

int main (int argc, char **argv)
{
  int msgs[1] = { 0 };
  uint32_t task = 0, win = 0, reason = 0;
  static uint32_t blk[64], w[22];
  if (argc < 2 || _swix (Wimp_Initialise, _INR (0, 3) | _OUT (1), 310, 0x4B534154, "slow redraw", msgs, &task))
    return 1;
  w[0] = 200, w[1] = 200, w[2] = 800, w[3] = 600;	/* visible area */
  w[6] = -1;						/* on top */
  w[7] = 0x80000002;					/* moveable, the new flags */
  w[8] = 0x01070207, w[9] = 0x000c0103;		/* colours */
  w[10] = 0, w[11] = -400, w[12] = 600, w[13] = 0;	/* work area */
  w[16] = 1;						/* Wimp sprite area */
  if (_swix (Wimp_CreateWindow, _IN (1) | _OUT (0), w, &win))
    return 1;
  blk[0] = win;
  memcpy (blk + 1, w, 7 * 4);
  _swix (Wimp_OpenWindow, _IN (1), blk);
  int redraws = 0, errors = 0;
  uint32_t start, now;
  _swix (OS_ReadMonotonicTime, _OUT (0), &start);
  do
    {
      if (_swix (Wimp_Poll, _INR (0, 1) | _OUT (0), 0, blk, &reason))
	break;
      if (reason == 1)
	{
	  int more = 0;
	  _kernel_oserror *e = _swix (Wimp_RedrawWindow, _IN (1) | _OUT (0), blk, &more);
	  while (!e && more)
	    {
	      compute (10);
	      e = _swix (Wimp_GetRectangle, _IN (1) | _OUT (0), blk, &more);
	    }
	  redraws++;
	  if (e)
	    {
	      errors++;
	      printf ("redraw %d: %s\n", redraws, e->errmess);
	    }
	  _swix (Wimp_ForceRedraw, _INR (0, 4), win, 0, -400, 600, 0);
	}
      else if (reason == 2)
	_swix (Wimp_OpenWindow, _IN (1), blk);
      _swix (OS_ReadMonotonicTime, _OUT (0), &now);
    }
  while (redraws < REDRAWS && now - start < 2000);
  FILE *f = fopen (argv[1], "w");		/* the test waits for this file */
  if (f)
    {
      fprintf (f, "redraws %d errors %d\n", redraws, errors);
      fclose (f);
    }
  _swix (Wimp_CloseDown, _INR (0, 1), task, 0x4B534154);
  return 0;
}
