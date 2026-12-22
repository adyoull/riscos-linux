/* gui.c: the benchmark as a small Wimp program: a window with a Go button and
   the output below it. One source for both builds:
     GUI_ARM   an ARM RISC OS program (UnixLib), emulated ARM
     GUI_X86   an x86-64 program (rox.h), the host CPU
   Press Go: the four kernels (bench.h), then CoreMark (EEMBC's, through
   coremark/core_portme.c). The run is not interleaved with the Wimp: the window
   doesn't answer until it ends. Closing the window quits.
   The window and its icons are built in code (the PRMs' block layouts, as in
   riscos-crossdev's examples/wimp). */
#include <stdint.h>
#include "fmt.h"
#include "bench.h"

#if defined (GUI_X86)
#include "rox.h"
#define NAME "Bench x86"
static uint32_t
gswi (uint32_t n, uint32_t r[10])
{
  return rox_swi (n | XFlag, r);	/* 1 if V was set: r[0] is the error block */
}
#define ADDR(p) ROX_ADDR (p)
int coremark_main (void);
#define COREMARK() coremark_main ()
#else
#include "kernel.h"
#include "swis.h"
#define NAME "Bench ARM"
static uint32_t
gswi (uint32_t n, uint32_t r[10])
{
  _kernel_swi_regs in, out;
  for (int i = 0; i < 10; i++) in.r[i] = (int) r[i];
  _kernel_oserror *e = _kernel_swi ((int) (n | 0x20000), &in, &out);
  if (e) { r[0] = (uint32_t) (uintptr_t) e; return 1; }
  for (int i = 0; i < 10; i++) r[i] = (uint32_t) out.r[i];
  return 0;
}
#define ADDR(p) ((uint32_t) (uintptr_t) (p))
int coremark_main (int argc, char *argv[]);
#define COREMARK() coremark_main (0, 0)
#endif

enum { WimpInitialise = 0x400C0, WimpCreateWindow = 0x400C1, WimpOpenWindow = 0x400C5,
       WimpCloseWindow = 0x400C6, WimpPoll = 0x400C7, WimpGetWindowState = 0x400CB,
       WimpSetIconState = 0x400CD, WimpCloseDown = 0x400DD, WimpReportError = 0x400DF,
       OSReadMonotonicTime = 0x42, OSReadVarVal = 0x23 };

#define LINES 24
#define LINEW 72			/* characters a line shows (the rest is cut off) */
#define LH 32			/* a line's height: the system font's, in OS units */
#define TOP 80			/* the Go button's band */
#define WIDTH (LINEW * 16 + 32)
#define HEIGHT (TOP + LINES * LH)

static char line[LINES][LINEW + 1];
static char gotext[4] = "Go";
static uint32_t window = (uint32_t) -1, task;
static int nlines;

static void
icon_redraw (int icon)
{
  uint32_t st[4] = { window, (uint32_t) icon, 0, 0 };	/* change nothing: redraw it */
  uint32_t r[10] = { 0, ADDR (st) };
  gswi (WimpSetIconState, r);
}

/* appends a line of output; at the bottom, the oldest scrolls off */
static void
ui_line (const char *s)
{
  if (nlines == LINES)
    {
      for (int i = 1; i < LINES; i++)
	for (int j = 0; j <= LINEW; j++) line[i - 1][j] = line[i][j];
      nlines--;
    }
  int n = 0;
  while (s[n] && n < LINEW) { line[nlines][n] = s[n]; n++; }
  line[nlines][n] = 0;
  nlines++;
  for (int i = 0; i < nlines; i++) icon_redraw (1 + i);
}

static void
ui_clear (void)
{
  for (int i = 0; i < LINES; i++) line[i][0] = 0;
  nlines = 0;
  for (int i = 0; i < LINES; i++) icon_redraw (1 + i);
}

/* text in pieces (CoreMark's printf calls) joined into lines */
static char pending[256];
static int npending;
void
cm_out (const char *s)
{
  for (; *s; s++)
    {
      if (*s == '\n' || npending >= (int) sizeof pending - 1)
	{
	  pending[npending] = 0; npending = 0;
	  ui_line (pending);
	}
      else if (*s != '\r')
	pending[npending++] = *s;
    }
}

static void
ui_printf (const char *f, ...)
{
  char b[160];
  fmt_va ap;
  __builtin_va_start (ap, f);
  fmt_v (b, sizeof b, f, ap);
  __builtin_va_end (ap);
  ui_line (b);
}

static uint32_t
now_ms (void)
{
  uint32_t r[10] = { 0 };
  gswi (OSReadMonotonicTime, r);
  return r[0] * 10;			/* centiseconds */
}

static void
kernel_done (const char *name, uint32_t ms, uint64_t check)
{
  ui_printf ("  %-10s %6u ms    check %llu", name, ms, (unsigned long long) check);
}

static void
run (void)
{
  ui_clear ();
  ui_line ("Running: the window won't answer until it is done.");
  ui_line ("");
  ui_line ("Kernels: time in ms, SMALLER IS FASTER");
  bench_all (now_ms, kernel_done);
  ui_line ("");
  ui_line ("CoreMark: 10 seconds or more, BIGGER SCORE IS FASTER");
  COREMARK ();
  ui_line ("");
  ui_line ("Done. Click Go to run it again.");
}

static void
report (const char *text)
{
  uint32_t e[18] = { 0 };
  char *m = (char *) &e[1];
  int n = 0;
  while (text[n] && n < 60) { m[n] = text[n]; n++; }
  uint32_t r[10] = { ADDR (e), 1, ADDR (NAME) };
  gswi (WimpReportError, r);
}

static int
create_window (void)
{
  enum { ICONS = 1 + LINES };
  static uint32_t b[22 + 8 * ICONS];
  b[0] = 40; b[1] = 160; b[2] = 40 + WIDTH; b[3] = 160 + HEIGHT;	/* where it opens (clear of the icon bar) */
  b[6] = (uint32_t) -1;
  b[7] = 0xFF000012;		/* new flags; title, back, close, toggle size, both scroll bars, size box;
				   movable; the Wimp redraws it */
  unsigned char *c = (unsigned char *) b;
  c[32] = 7; c[33] = 2; c[34] = 7; c[35] = 1;	/* title and work area colours */
  c[36] = 3; c[37] = 1; c[38] = 12;
  b[10] = 0; b[11] = (uint32_t) -HEIGHT; b[12] = WIDTH; b[13] = 0;	/* the work area */
  b[14] = 0x3D;			/* the title: text, border, centred, filled */
  b[15] = 0;			/* the window's own background reports nothing */
  b[16] = 1;			/* sprites from the Wimp's pool */
  b[17] = 300 | (200 << 16);	/* smallest it can be made: width, height (OS units) */
  const char *t = NAME;
  for (int i = 0; i < 12 && t[i]; i++) c[72 + i] = (unsigned char) t[i];
  b[21] = ICONS;
  uint32_t *ic = &b[22];
  /* icon 0: Go (a click button) */
  ic[0] = 16; ic[1] = (uint32_t) -(TOP - 12); ic[2] = 16 + 120; ic[3] = (uint32_t) -12;
  ic[4] = 0x0700313D;		/* text, border, centred, filled, indirected; click; black on white */
  ic[5] = ADDR (gotext); ic[6] = (uint32_t) -1; ic[7] = sizeof gotext;
  /* icons 1...: the lines of output (indirected text, left, black on the window's grey) */
  for (int i = 0; i < LINES; i++)
    {
      ic += 8;
      ic[0] = 16; ic[1] = (uint32_t) -(TOP + (i + 1) * LH); ic[2] = WIDTH - 16; ic[3] = (uint32_t) -(TOP + i * LH);
      ic[4] = 0x07000111;	/* text, vertically centred, indirected; black on grey */
      ic[5] = ADDR (line[i]); ic[6] = (uint32_t) -1; ic[7] = LINEW + 1;
    }
  uint32_t r[10] = { 0, ADDR (b) };
  if (gswi (WimpCreateWindow, r))
    return report ((const char *) (uintptr_t) r[0] + 4), 1;
  window = r[0];
  return 0;
}

static void
open_window (uint32_t *b)
{
  uint32_t r[10] = { 0, ADDR (b) };
  gswi (WimpOpenWindow, r);
}

/* for tests with no mouse: if the system variable Bench$AutoRun is set, Go is pressed
   once, when the window has been drawn */
static int
autorun_wanted (void)
{
  static const char name[] = "Bench$AutoRun";
  char buf[8];
  uint32_t r[10] = { ADDR (name), ADDR (buf), sizeof buf, 0, 0 };
  return !gswi (OSReadVarVal, r);
}

int
main (void)
{
  static const uint32_t messages[] = { 0 };	/* only Message_Quit, always sent */
  uint32_t r[10] = { 310, 0x4B534154, ADDR (NAME), ADDR (messages) };
  if (gswi (WimpInitialise, r))
    return 1;			/* (not in the desktop) */
  task = r[1];
  if (create_window ())
    return 2;
  static uint32_t blk[64];
  blk[0] = window;
  uint32_t g[10] = { 0, ADDR (blk) };
  gswi (WimpGetWindowState, g);
  blk[7] = (uint32_t) -1;		/* in front */
  open_window (blk);
  int autorun = autorun_wanted ();
  for (int quit = 0; !quit;)
    {
      /* no null events, except while waiting to press Go for a test */
      uint32_t p[10] = { autorun ? 0u : 1u, ADDR (blk) };
      if (gswi (WimpPoll, p))
	break;
      switch (p[0])
	{
	case 0:
	  if (autorun) { autorun = 0; run (); }
	  break;
	case 2: open_window (blk); break;
	case 3: quit = 1; break;			/* the close icon */
	case 6:					/* a click: Go (icon 0) */
	  if (blk[3] == window && blk[4] == 0 && (blk[2] & 5))
	    run ();
	  break;
	case 17: case 18:
	  if (blk[4] == 0) quit = 1;		/* Message_Quit */
	  break;
	}
    }
  uint32_t cl[10] = { task, 0x4B534154 };
  gswi (WimpCloseDown, cl);
  return 0;
}
