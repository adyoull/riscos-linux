/* wimp: a Wimp task in x86-64 machine code. Puts an icon on the icon bar,
   polls, changes the icon's text when it is clicked (Select), and quits
   when RISC OS asks it to (the desktop shutting down, or Quit in the Task
   Manager). */
#include "rox.h"

enum { Wimp_CreateIcon = 0x400C2, Wimp_SetIconState = 0x400CD };

static uint32_t
swi (uint32_t n, uint32_t a, uint32_t b, uint32_t c, uint32_t d, uint32_t *out)
{
  uint32_t r[10] = { a, b, c, d };
  uint32_t v = rox_swi (n | XFlag, r);
  if (out)
    for (int i = 0; i < 4; i++)
      out[i] = r[i];
  return v;
}

int
main (void)
{
  static const char name[] = "x86-64 demo";
  uint32_t o[4];
  if (swi (Wimp_Initialise, 310, 0x4B534154, ROX_ADDR (name), 0, o))
    {
      rox_write0 ("Wimp_Initialise failed (not in the desktop?)\r\n");
      return 1;
    }
  uint32_t task = o[1];
  /* the icon: window -2 is the icon bar (right), bounding box, flags, text */
  struct { int32_t win, x0, y0, x1, y1; uint32_t flags; char text[12]; }
    __attribute__ ((aligned (4))) icon = { -2, 0, -16, 140, 84,
      0x0700303D /* text, border, centred, filled, click; black on white */, "x86-64" };
  uint32_t ih;
  if (swi (Wimp_CreateIcon, 0, ROX_ADDR (&icon), 0, 0, o))
    return 2;
  ih = o[0];
  uint32_t block[64] __attribute__ ((aligned (4)));
  int clicks = 0;
  for (;;)
    {
      uint32_t r[10] = { 1 /* no null events */, ROX_ADDR (block) };
      if (rox_swi (Wimp_Poll | XFlag, r))
	break;
      uint32_t reason = r[0];
      if (reason == 17 || reason == 18)	/* a message: Quit is action 0 */
	{
	  if (block[4] == 0)
	    break;
	}
      else if (reason == 6 && block[3] == (uint32_t) -2 && block[4] == ih)	/* a click on our icon: window -2 (icon bar), icon ih */
	{
	  clicks++;
	  struct { int32_t win, icon; uint32_t eor, clear; } st = { -2, (int32_t) ih, 1u << 21, 0 };
	  swi (Wimp_SetIconState, 0, ROX_ADDR (&st), 0, 0, 0);
	}
    }
  swi (Wimp_CloseDown, task, 0x4B534154, 0, 0, 0);
  return 0;
}
