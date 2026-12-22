/* A stand-in for the game, to test the host without the game's files: draws a moving pattern for 150 frames, plays a
   tone, reads the keyboard and mouse, and says what happened on stderr. */
#include <stdio.h>
#include "C99/Types.h"
#include "Magnetoids/Magnetoids.h"
struct magstate { magnetoids_host_t h; u8 screen[MAGNETOIDS_WIDTH * MAGNETOIDS_HEIGHT]; };
static struct magstate s;
magstate_t *magnetoids_create(const char *p, const magnetoids_host_t *h) { (void) p; s.h = *h; return &s; }
void magnetoids_destroy(magstate_t *m) { (void) m; fprintf(stderr, "destroyed\n"); }
const u8 *magnetoids_display(const magstate_t *m) { return m->screen; }
u32 magnetoids_palette(u8 p) { return (u32) p * 0x010101u; }
void magnetoids_run(magstate_t *m)
{
  static s16 tone[441 * 2];
  u32 t0 = m->h.centiseconds(m->h.opaque);
  int f, i, dx, dy, keys = 0, maxq = 0;
  for (i = 0; i < 441; i++) tone[2 * i] = tone[2 * i + 1] = (i / 50 & 1) ? 6000 : -6000;
  fprintf(stderr, "running\n");
  for (f = 0; f < 150; f++) {
    for (i = 0; i < (int) sizeof m->screen; i++) m->screen[i] = (u8) (i + f);
    if (m->h.sound_play) {
      if (m->h.sound_queued(m->h.opaque) < 3000) m->h.sound_play(m->h.opaque, tone, 441, 22050);
      i = m->h.sound_queued(m->h.opaque); if (i > maxq) maxq = i;
    }
    keys += m->h.key_pressed(m->h.opaque, 112) + (m->h.read_key(m->h.opaque) != -1);
    m->h.mouse_motion(m->h.opaque, &dx, &dy);
    m->h.vsync(m->h.opaque);
  }
  fprintf(stderr, "150 frames in %u cs; sound %s, most queued %d; keys seen %d\n",
          (unsigned) (m->h.centiseconds(m->h.opaque) - t0), m->h.sound_play ? "open" : "none", maxq, keys);
}
