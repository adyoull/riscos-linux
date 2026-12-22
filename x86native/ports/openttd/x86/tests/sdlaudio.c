/* SDL audio on x86-64 RISC OS: opens the audio device (SDL's OSS driver over /dev/dsp, with its audio
   thread), plays a 440 Hz tone for a second from the callback, closes it. */
#include <stdio.h>
#include <math.h>
#include <SDL.h>

static int phase;
static volatile int callbacks;
static void cb (void *u, Uint8 *stream, int len)
{
  (void) u;
  Sint16 *s = (Sint16 *) stream;
  for (int i = 0; i < len / 4; i++, phase++)
    s[2 * i] = s[2 * i + 1] = (Sint16) (8000 * sin (2 * M_PI * 440 * phase / 44100.0));
  if (callbacks < 3) fprintf (stderr, "callback %d len %d\n", callbacks, len);
  callbacks++;
}

int main (void)
{
  fprintf (stderr, "SDL_Init\n");
  if (SDL_Init (SDL_INIT_AUDIO) != 0) { fprintf (stderr, "SDL_Init: %s\n", SDL_GetError ()); return 1; }
  fprintf (stderr, "driver: %s\n", SDL_GetCurrentAudioDriver ());
  SDL_AudioSpec want = { 0 }, got;
  want.freq = 44100; want.format = AUDIO_S16SYS; want.channels = 2; want.samples = 1024; want.callback = cb;
  if (SDL_OpenAudio (&want, &got) != 0) { fprintf (stderr, "SDL_OpenAudio: %s\n", SDL_GetError ()); return 1; }
  fprintf (stderr, "got freq %d channels %d samples %d\n", got.freq, got.channels, got.samples);
  SDL_PauseAudio (0);
  Uint32 t0 = SDL_GetTicks ();
  while (SDL_GetTicks () - t0 < 1000)
    SDL_Delay (20);
  fprintf (stderr, "callbacks: %d\n", callbacks);
  SDL_CloseAudio ();
  fprintf (stderr, "closed\n");
  SDL_Quit ();
  fprintf (stderr, "%s\n", callbacks > 20 ? "PASS" : "FAIL");
  return callbacks > 20 ? 0 : 1;
}
