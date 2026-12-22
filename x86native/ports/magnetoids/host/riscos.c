/* The RISC OS host for Magnetoids in C (dpt/Magnetoids-in-C, MIT): the game's screen scaled to the desktop mode by the
   largest whole number that fits, written straight to screen memory (32bpp modes), RISC OS's keyboard and mouse, 50 Hz
   from the monotonic timer, sound through /dev/dsp (SharedSound). A Wimp task that does not poll while the game runs,
   so it has the screen to itself, and has the desktop redrawn when it ends.
   Usage: magnetoids path/to/Proggy (the demo) or path/to/Maincode (the full game) */
#include <setjmp.h>
#include <stdio.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/soundcard.h>
#include <swis.h>

#include "C99/Types.h"
#include "Magnetoids/Magnetoids.h"

#define W MAGNETOIDS_WIDTH
#define H MAGNETOIDS_HEIGHT

static magstate_t *game;
static u32 *screen;                  /* top left of the scaled picture */
static int stride, scale;            /* pixels per screen line, and the scale */
static u32 pal[256];
static int centre_x, centre_y, mouse_dx, mouse_dy;
static unsigned next_cs;
static int audio = -1, audio_rate;

static unsigned monotonic(void)
{
  unsigned t = 0;
  _swix(OS_ReadMonotonicTime, _OUT(0), &t);
  return t;
}

static int key_pressed(void *o, int key)
{
  int r = 0;
  (void) o;
  _swix(OS_Byte, _INR(0, 2) | _OUT(1), 129, ~key & 0xff, 0xff, &r);
  return r == 0xff;
}

static int read_key(void *o)
{
  int c = 0, flags = 0;
  (void) o;
  _swix(OS_Byte, _INR(0, 1) | _OUT(2) | _OUT(_FLAGS), 145, 0, &c, &flags);
  return (flags & _C) ? -1 : c & 0xff;
}

static void mouse_set(int x, int y)
{
  unsigned char b[5] = { 3, x & 0xff, x >> 8, y & 0xff, y >> 8 };
  _swix(OS_Word, _INR(0, 1), 21, b);
}

/* the pointer is read and put back in the middle once a frame, so it never reaches an edge */
static void mouse_poll(void)
{
  int x = centre_x, y = centre_y;
  _swix(OS_Mouse, _OUTR(0, 1), &x, &y);
  mouse_dx += x - centre_x;
  mouse_dy += y - centre_y;
  if (x != centre_x || y != centre_y)
    mouse_set(centre_x, centre_y);
}

static void mouse_motion(void *o, int *dx, int *dy)
{
  (void) o;
  mouse_poll();
  *dx = mouse_dx / 2;               /* OS units: two to a pixel */
  *dy = mouse_dy / 2;
  mouse_dx -= *dx * 2;
  mouse_dy -= *dy * 2;
}

static u32 centiseconds(void *o)
{
  (void) o;
  return monotonic();
}

static void vsync(void *o)
{
  const u8 *src;
  int x, y, i;
  (void) o;
  while ((int) (next_cs - monotonic()) > 0)
    usleep(1000);
  _swix(OS_Byte, _IN(0), 19);
  if ((int) (monotonic() - next_cs) > 10)
    next_cs = monotonic();          /* fell behind: start again from now */
  next_cs += 2;                     /* 50 Hz */
  src = magnetoids_display(game);
  for (y = 0; y < H; y++, src += W) {
    u32 line[W * 8], *p = line;
    for (x = 0; x < W; x++)
      for (i = 0; i < scale; i++)
        *p++ = pal[src[x]];
    for (i = 0; i < scale; i++)
      memcpy(screen + (size_t) (y * scale + i) * stride, line, (size_t) W * scale * 4);
  }
  mouse_poll();
}

static void sound_play(void *o, const s16 *samples, int frames, int rate_hz)
{
  (void) o;
  if (rate_hz != audio_rate) {
    int r = rate_hz;
    ioctl(audio, SNDCTL_DSP_SPEED, &r);
    audio_rate = rate_hz;
  }
  if (write(audio, samples, (size_t) frames * 4) < 0)
    audio_rate = 0;
}

static int sound_queued(void *o)
{
  int bytes = 0;
  (void) o;
  ioctl(audio, SNDCTL_DSP_GETODELAY, &bytes);
  return bytes / 4;
}

static void sound_open(void)
{
  int fmt = AFMT_S16_LE, ch = 2;
  audio = open("/dev/dsp", O_WRONLY | O_NONBLOCK);
  if (audio < 0)
    return;
  ioctl(audio, SNDCTL_DSP_SETFMT, &fmt);
  ioctl(audio, SNDCTL_DSP_CHANNELS, &ch);
}

static int mode_var(int n)
{
  int v = 0;
  _swix(OS_ReadModeVariable, _INR(0, 1) | _OUT(2), -1, n, &v);
  return v;
}

static int screen_open(void)
{
  int in[2] = { 148, -1 }, base = 0, i;
  int xw = mode_var(11) + 1, yw = mode_var(12) + 1, xe = mode_var(4), ye = mode_var(5);
  if (mode_var(9) != 5) {
    fprintf(stderr, "Magnetoids needs a screen mode with 16 million colours\n");
    return 0;
  }
  stride = mode_var(6) / 4;
  scale = xw / W < yw / H ? xw / W : yw / H;
  if (scale < 1 || scale > 8)
    scale = scale < 1 ? 0 : 8;
  if (!scale)
    return 0;
  _swix(OS_ReadVduVariables, _INR(0, 1), in, &base);   /* 148: the start of the screen's first bank */
  for (i = 0; i < 256; i++) {
    u32 c = magnetoids_palette((u8) i);                /* 0x00RRGGBB -> the screen's &00BBGGRR */
    pal[i] = (c >> 16 & 0xff) | (c & 0xff00) | (c & 0xff) << 16;
  }
  for (i = 0; i < yw; i++)
    memset((u32 *) (size_t) base + (size_t) i * stride, 0, (size_t) xw * 4);
  screen = (u32 *) (size_t) base + (size_t) ((yw - H * scale) / 2) * stride + (xw - W * scale) / 2;
  centre_x = (xw << xe) / 2;
  centre_y = (yw << ye) / 2;
  return 1;
}

int main(int argc, char *argv[])
{
  static const int messages[] = { 0 };
  magnetoids_host_t host;
  int task = 0, old_escape = 0, rc = 0;

  if (argc != 2) {
    fprintf(stderr, "usage: magnetoids path/to/Proggy or path/to/Maincode\n");
    return 1;
  }
  memset(&host, 0, sizeof host);
  host.vsync = vsync;
  host.key_pressed = key_pressed;
  host.read_key = read_key;
  host.centiseconds = centiseconds;
  host.mouse_motion = mouse_motion;
  sound_open();
  if (audio >= 0) {
    host.sound_play = sound_play;
    host.sound_queued = sound_queued;
  }
  game = magnetoids_create(argv[1], &host);
  if (!game) {
    _swix(Wimp_Initialise, _INR(0, 3), 310, 0x4b534154, "Magnetoids", messages);
    static struct { int num; char text[252]; } err = { 1,
      "Magnetoids cannot load the game. Put the demo's Proggy or the full game's Maincode in !Magnetoids." };
    _swix(Wimp_ReportError, _INR(0, 2), &err, 1, "Magnetoids");
    _swix(Wimp_CloseDown, 0);
    return 1;
  }
  _swix(Wimp_Initialise, _INR(0, 3) | _OUT(1), 310, 0x4b534154, "Magnetoids", messages, &task);
  if (screen_open()) {
    _swix(OS_Byte, _INR(0, 2) | _OUT(1), 229, 1, 0, &old_escape);    /* Escape is a key, not an interrupt */
    _swix(OS_Byte, _INR(0, 1), 106, 0);                               /* no pointer */
    _swix(OS_RemoveCursors, 0);
    mouse_set(centre_x, centre_y);
    next_cs = monotonic();
    magnetoids_run(game);
    _swix(OS_RestoreCursors, 0);
    _swix(OS_Byte, _INR(0, 1), 106, 1);
    _swix(OS_Byte, _INR(0, 2), 229, old_escape, 0);
    _swix(OS_Byte, _INR(0, 1), 15, 1);                                /* flush the keys typed at the game */
    _swix(Wimp_ForceRedraw, _INR(0, 4), -1, 0, 0, 1 << 16, 1 << 16);
  } else
    rc = 1;
  _swix(Wimp_CloseDown, _INR(0, 1), task, 0x4b534154);
  magnetoids_destroy(game);
  if (audio >= 0)
    close(audio);
  return rc;
}
