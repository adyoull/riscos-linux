/* sndmixtest: a host test of rol-snd's card choice and mixer defaults
 * (images/fe/rol-snd.c, included here), against fake cards: the ALSA
 * files it reads (/proc/asound, /dev/snd/controlC*) are made under a
 * temporary directory and its control ioctls answered from tables of the
 * cards' controls (the names, types and ranges of the kernel's drivers:
 * sound/soc/codecs/es8316.c, hdmi-codec.c). The cards are a RockPro64's:
 * "Analog" (audio-graph-card, the ES8316 at the headphone socket) and
 * "hdmi-sound" (simple-audio-card, dw-hdmi's I2S), then a USB card.
 * Prints each check and "sndmixtest: N passed, M failed".
 *
 * Build: cc -O2 -Wall -o sndmixtest tools/sndmixtest.c -lpthread
 * Copyright (c) 2026 Andrew Youll. MIT licence (see LICENSE). */
#define _GNU_SOURCE
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <sound/asound.h>

static char root[PATH_MAX];

static const char *
fake_path (const char *p, char *buf, size_t n)
{
  if (!strncmp (p, "/proc/asound", 12) || !strncmp (p, "/dev/snd", 8))
    {
      snprintf (buf, n, "%s%s", root, p);
      return buf;
    }
  return p;
}

/* --- the fake cards' controls -------------------------------------------- */

enum { B = SNDRV_CTL_ELEM_TYPE_BOOLEAN, I = SNDRV_CTL_ELEM_TYPE_INTEGER,
       E = SNDRV_CTL_ELEM_TYPE_ENUMERATED, Y = SNDRV_CTL_ELEM_TYPE_BYTES };
struct ctl
{
  const char *name;
  int type, count, min, max;
  const char *items[5];
  long value[2];
  int iface, writes;
};
static const char *const hpmux[] = { "lin1-rin1", "lin2-rin2", "lin-rin with Boost", "lin-rin with Boost and PGA", NULL };
#define HPMUX { hpmux[0], hpmux[1], hpmux[2], hpmux[3], NULL }

/* the ES8316's (es8316.c: its controls, then its DAPM widgets' controls,
   at their reset values) */
static struct ctl es8316[] = {
  { "Headphone Playback Volume", I, 2, 0, 3, {0}, {0, 0}, 2, 0 },
  { "Headphone Mixer Volume", I, 2, 0, 11, {0}, {0, 0}, 2, 0 },
  { "Playback Polarity", E, 1, 0, 0, { "Normal", "R Invert", "L Invert", "L + R Invert" }, {0}, 2, 0 },
  { "DAC Playback Volume", I, 2, 0, 192, {0}, {0, 0}, 2, 0 },
  { "DAC Soft Ramp Switch", B, 1, 0, 1, {0}, {1}, 2, 0 },
  { "DAC Notch Filter Switch", B, 1, 0, 1, {0}, {0}, 2, 0 },
  { "Mic Boost Switch", B, 1, 0, 1, {0}, {0}, 2, 0 },
  { "ADC Capture Volume", I, 1, 0, 192, {0}, {0}, 2, 0 },
  { "ALC Capture Switch", B, 1, 0, 1, {0}, {0}, 2, 0 },
  { "ALC Capture Noise Gate Type", E, 1, 0, 0, { "Constant PGA Gain", "Mute ADC Output" }, {0}, 2, 0 },
  { "Differential Mux", E, 1, 0, 0, { "lin1-rin1", "lin2-rin2", "lin1-rin1 with 20db Boost", "lin2-rin2 with 20db Boost" }, {0}, 2, 0 },
  { "Digital Mic Mux", E, 1, 0, 0, { "dmic disable", "dmic data at high level", "dmic data at low level" }, {0}, 2, 0 },
  { "DAC Source Mux", E, 1, 0, 0, { "LDATA TO LDAC, RDATA TO RDAC", "LDATA TO LDAC, LDATA TO RDAC",
				   "RDATA TO LDAC, RDATA TO RDAC", "RDATA TO LDAC, LDATA TO RDAC" }, {0}, 2, 0 },
  { "Left Headphone Mux", E, 1, 0, 0, HPMUX, {0}, 2, 0 },
  { "Right Headphone Mux", E, 1, 0, 0, HPMUX, {0}, 2, 0 },
  { "Left Headphone Mixer LLIN Switch", B, 1, 0, 1, {0}, {0}, 2, 0 },
  { "Left Headphone Mixer Left DAC Switch", B, 1, 0, 1, {0}, {0}, 2, 0 },
  { "Right Headphone Mixer RLIN Switch", B, 1, 0, 1, {0}, {0}, 2, 0 },
  { "Right Headphone Mixer Right DAC Switch", B, 1, 0, 1, {0}, {0}, 2, 0 },
  { NULL, 0, 0, 0, 0, {0}, {0}, 0, 0 }
};
/* hdmi-codec's: the ELD (bytes, PCM), IEC958 and the channel map */
static struct ctl hdmi[] = {
  { "ELD", Y, 128, 0, 0, {0}, {0}, SNDRV_CTL_ELEM_IFACE_PCM, 0 },
  { "IEC958 Playback Mask", Y, 24, 0, 0, {0}, {0}, SNDRV_CTL_ELEM_IFACE_PCM, 0 },
  { "Playback Channel Map", I, 8, 0, 36, {0}, {0}, SNDRV_CTL_ELEM_IFACE_PCM, 0 },
  { NULL, 0, 0, 0, 0, {0}, {0}, 0, 0 }
};
/* a USB card's, with a name the ES8316's table has too */
static struct ctl usb[] = {
  { "PCM Playback Volume", I, 2, 0, 127, {0}, {10, 10}, 2, 0 },
  { "PCM Playback Switch", B, 1, 0, 1, {0}, {1}, 2, 0 },
  { "Headphone Playback Volume", I, 2, 0, 100, {0}, {7, 7}, 2, 0 },
  { NULL, 0, 0, 0, 0, {0}, {0}, 0, 0 }
};

static unsigned char eld[128];	/* the screen's ELD (zeros: no screen) */

struct fcard { const char *id, *driver, *name, *longname; struct ctl *ctls; };
static struct fcard fcards[4];
static int fd_card[1024];	/* fd -> card + 1 */

static int
fake_open (const char *p, int flags, ...)
{
  char buf[PATH_MAX];
  int n, fd = open (fake_path (p, buf, sizeof buf), flags & ~O_NOFOLLOW, 0644);
  if (fd >= 0 && fd < 1024)
    fd_card[fd] = sscanf (p, "/dev/snd/controlC%d", &n) == 1 ? n + 1 : 0;
  return fd;
}

static DIR *
fake_opendir (const char *p)
{
  char buf[PATH_MAX];
  return opendir (fake_path (p, buf, sizeof buf));
}

static int
fake_access (const char *p, int m)
{
  char buf[PATH_MAX];
  return access (fake_path (p, buf, sizeof buf), m);
}

static struct ctl *
ctl_of (struct fcard *c, const struct snd_ctl_elem_id *id)
{
  return id->numid >= 1 ? &c->ctls[id->numid - 1] : NULL;
}

static int
fake_ioctl (int fd, unsigned long req, ...)
{
  va_list ap;
  va_start (ap, req);
  void *arg = va_arg (ap, void *);
  va_end (ap);
  if (fd < 0 || fd >= 1024 || !fd_card[fd])
    return errno = ENOTTY, -1;
  struct fcard *c = &fcards[fd_card[fd] - 1];
  if (req == SNDRV_CTL_IOCTL_CARD_INFO)
    {
      struct snd_ctl_card_info *ci = arg;
      memset (ci, 0, sizeof *ci);
      snprintf ((char *) ci->id, sizeof ci->id, "%s", c->id);
      snprintf ((char *) ci->driver, sizeof ci->driver, "%s", c->driver);
      snprintf ((char *) ci->name, sizeof ci->name, "%s", c->name);
      snprintf ((char *) ci->longname, sizeof ci->longname, "%s", c->longname);
      return 0;
    }
  if (req == SNDRV_CTL_IOCTL_ELEM_LIST)
    {
      struct snd_ctl_elem_list *l = arg;
      unsigned n = 0;
      while (c->ctls[n].name)
	n++;
      l->count = n;
      l->used = 0;
      for (unsigned i = 0; i < n && i < l->space; i++)
	{
	  memset (&l->pids[i], 0, sizeof l->pids[i]);
	  l->pids[i].numid = i + 1;
	  l->pids[i].iface = c->ctls[i].iface;
	  snprintf ((char *) l->pids[i].name, sizeof l->pids[i].name, "%s", c->ctls[i].name);
	  l->used++;
	}
      return 0;
    }
  if (req == SNDRV_CTL_IOCTL_ELEM_INFO)
    {
      struct snd_ctl_elem_info *in = arg;
      struct ctl *k = ctl_of (c, &in->id);
      if (!k)
	return errno = ENOENT, -1;
      unsigned item = in->value.enumerated.item;
      in->type = k->type;
      in->count = k->count;
      in->access = SNDRV_CTL_ELEM_ACCESS_READ | (k->type == Y ? 0 : SNDRV_CTL_ELEM_ACCESS_WRITE);
      if (k->type == I)
	{
	  in->value.integer.min = k->min;
	  in->value.integer.max = k->max;
	}
      else if (k->type == E)
	{
	  unsigned items = 0;
	  while (items < 5 && k->items[items])
	    items++;
	  in->value.enumerated.items = items;
	  if (item < items)
	    snprintf (in->value.enumerated.name, sizeof in->value.enumerated.name, "%s", k->items[item]);
	}
      return 0;
    }
  if (req == SNDRV_CTL_IOCTL_ELEM_READ || req == SNDRV_CTL_IOCTL_ELEM_WRITE)
    {
      struct snd_ctl_elem_value *v = arg;
      struct ctl *k = ctl_of (c, &v->id);
      if (!k)
	return errno = ENOENT, -1;
      int w = req == SNDRV_CTL_IOCTL_ELEM_WRITE;
      if (w)
	k->writes++;
      for (int i = 0; i < 2 && i < k->count; i++)
	if (k->type == E)
	  w ? (void) (k->value[i] = v->value.enumerated.item[i]) : (void) (v->value.enumerated.item[i] = k->value[i]);
	else if (k->type != Y)
	  w ? (void) (k->value[i] = v->value.integer.value[i]) : (void) (v->value.integer.value[i] = k->value[i]);
      if (k->type == Y && !w)
	memcpy (v->value.bytes.data, eld, sizeof eld);
      return 0;
    }
  return errno = ENOTTY, -1;
}

#define open(...) fake_open (__VA_ARGS__)
#define opendir(p) fake_opendir (p)
#define access(p, m) fake_access (p, m)
#define ioctl(...) fake_ioctl (__VA_ARGS__)
#define main rol_snd_main
#include "../images/fe/rol-snd.c"
#undef main
#undef open
#undef opendir
#undef access
#undef ioctl

/* --- the fake files ---------------------------------------------------- */

static void
put (const char *rel, const char *text)
{
  char p[PATH_MAX];
  snprintf (p, sizeof p, "%s%s", root, rel);
  for (char *s = p + strlen (root) + 1; (s = strchr (s, '/')); s++)
    {
      *s = 0;
      mkdir (p, 0755);
      *s = '/';
    }
  FILE *f = fopen (p, "w");
  fputs (text, f);
  fclose (f);
}

static void
rm (const char *rel)
{
  char p[PATH_MAX];
  snprintf (p, sizeof p, "%s%s", root, rel);
  unlink (p);
}

static void
rockpro64 (int with_usb)
{
  fcards[0] = (struct fcard) { "Analog", "audio-graph-card", "Analog", "Analog", es8316 };
  fcards[1] = (struct fcard) { "hdmisound", "hdmi-sound", "hdmi-sound", "hdmi-sound", hdmi };
  fcards[2] = (struct fcard) { "Device", "USB-Audio", "USB Audio Device",
			       "C-Media USB Audio Device at usb-xhci-hcd.0.auto-1.2, full speed", usb };
  char cards[1024], pcm[1024];
  snprintf (cards, sizeof cards,
	    " 0 [Analog         ]: audio-graph-card - Analog\n                      Analog\n"
	    " 1 [hdmisound      ]: hdmi-sound - hdmi-sound\n                      hdmi-sound\n%s",
	    with_usb ? " 2 [Device         ]: USB-Audio - USB Audio Device\n"
		       "                      C-Media USB Audio Device at usb-xhci-hcd.0.auto-1.2, full speed\n" : "");
  snprintf (pcm, sizeof pcm,
	    "00-00: ff890000.i2s-ES8316 HiFi ES8316 HiFi-0 : ff890000.i2s-ES8316 HiFi ES8316 HiFi-0 : playback 1 : capture 1\n"
	    "01-00: ff8a0000.i2s-i2s-hifi i2s-hifi-0 : ff8a0000.i2s-i2s-hifi i2s-hifi-0 : playback 1\n%s",
	    with_usb ? "02-00: USB Audio : USB Audio : playback 1 : capture 1\n" : "");
  put ("/proc/asound/cards", cards);
  put ("/proc/asound/pcm", pcm);
  put ("/proc/asound/card0/id", "Analog\n");
  put ("/proc/asound/card1/id", "hdmisound\n");
  put ("/dev/snd/controlC0", "");
  put ("/dev/snd/controlC1", "");
  if (with_usb)
    {
      put ("/proc/asound/card2/id", "Device\n");
      put ("/proc/asound/card2/usbid", "0d8c:0014\n");
      put ("/dev/snd/controlC2", "");
    }
  else
    {
      rm ("/proc/asound/card2/id");
      rm ("/proc/asound/card2/usbid");
    }
}

static int passed, failed;
static void
check (int ok, const char *what)
{
  printf ("%s: %s\n", ok ? "ok  " : "FAIL", what);
  ok ? passed++ : failed++;
}

static struct ctl *
find (struct ctl *t, const char *name)
{
  for (; t->name; t++)
    if (!strcmp (t->name, name))
      return t;
  return NULL;
}

int
main (void)
{
  snprintf (root, sizeof root, "/tmp/sndmixtest.XXXXXX");
  if (!mkdtemp (root))
    return 2;
  /* rol-snd's log to /dev/null unless -v */
  if (!getenv ("SNDMIXTEST_LOG"))
    if (!freopen ("/dev/null", "w", stderr))
      return 2;

  /* which codec: by controls alone, by the PCM's name, by the card's names */
  const char *ctls[64];
  unsigned n = 0;
  for (struct ctl *k = es8316; k->name; k++)
    ctls[n++] = k->name;
  check (codec_of ("Analog audio-graph-card Analog Analog ", "", ctls, n) == 0, "ES8316 known by its controls");
  check (codec_of ("Analog audio-graph-card Analog Analog ",
		   "00-00: ff890000.i2s-ES8316 HiFi ES8316 HiFi-0 : x : playback 1", NULL, 0) == 0,
	 "ES8316 known by its PCM's name");
  check (codec_of ("rockchipes8316c simple-card rockchip,es8316-codec rockchip,es8316-codec ", "", NULL, 0) == 0,
	 "Pinebook Pro's ES8316 known by its card's name");
  n = 0;
  for (struct ctl *k = usb; k->name; k++)
    ctls[n++] = k->name;
  check (codec_of ("Device USB-Audio USB Audio Device C-Media ", "02-00: USB Audio : USB Audio", ctls, n) < 0,
	 "a USB card is no codec of the table");
  check (mixer_default (-1, "Device USB-Audio USB Audio Device", "Headphone Playback Volume") == NULL,
	 "no default for a USB card's Headphone Playback Volume");
  check (mixer_default (0, "Analog audio-graph-card", "Left Headphone Mixer Left DAC Switch")
	 && !strcmp (mixer_default (0, "Analog audio-graph-card", "Left Headphone Mixer Left DAC Switch"), "on"),
	 "ES8316: Left Headphone Mixer Left DAC Switch on");

  /* the choice of card */
  struct card c;
  rockpro64 (0);
  memset (eld, 0, sizeof eld);
  check (choose_card (&c) == 0 && c.num == 0 && c.score == 200,
	 "RockPro64, HDMI screen without speakers: the headphone socket (Analog, 200)");
  /* an ELD of a screen with speakers: version 2 at byte 0, SAD count 1 in byte 5's top bits */
  eld[0] = 0x10;
  eld[4] = 0x10;
  eld[5] = 0x10;
  check (choose_card (&c) == 0 && c.num == 1 && c.score == 300,
	 "RockPro64, HDMI screen with speakers: HDMI (hdmi-sound, 300)");
  rockpro64 (1);
  check (choose_card (&c) == 0 && c.num == 2 && c.score == 400, "a USB card plugged in: USB (400)");
  memset (eld, 0, sizeof eld);
  check (choose_card (&c) == 0 && c.num == 2, "USB still first with no screen");
  check (card_score (1, "hdmisound", "hdmi-sound") == 50, "hdmi-sound with no screen: 50 (below the headphones)");
  check (card_score (0, "Analog", "Analog") == 200, "Analog (ES8316): headphones, 200");

  /* the mixer: the defaults the first time, not after; set= each time */
  mixer_setup (0);
  check (find (es8316, "Left Headphone Mixer Left DAC Switch")->value[0] == 1
	 && find (es8316, "Right Headphone Mixer Right DAC Switch")->value[0] == 1, "first open: the DAC switches on");
  check (find (es8316, "DAC Playback Volume")->value[0] == 192 && find (es8316, "DAC Playback Volume")->value[1] == 192,
	 "DAC Playback Volume 192 (0 dB) both channels");
  check (find (es8316, "Headphone Mixer Volume")->value[0] == 11, "Headphone Mixer Volume 11 (0 dB)");
  check (find (es8316, "Headphone Playback Volume")->value[0] == 2, "Headphone Playback Volume 2 (-12 dB, not full)");
  check (find (es8316, "DAC Source Mux")->value[0] == 0 && find (es8316, "DAC Source Mux")->writes == 1,
	 "DAC Source Mux set to LDATA TO LDAC, RDATA TO RDAC");
  check (find (es8316, "Left Headphone Mux")->writes == 0 && find (es8316, "Left Headphone Mixer LLIN Switch")->writes == 0,
	 "the analogue input's mux and switches left be");
  /* the user turns it down (alsamixer); a second open leaves it */
  find (es8316, "Headphone Playback Volume")->value[0] = 1;
  find (es8316, "Left Headphone Mixer Left DAC Switch")->value[0] = 0;
  mixer_setup (0);
  check (find (es8316, "Headphone Playback Volume")->value[0] == 1
	 && find (es8316, "Left Headphone Mixer Left DAC Switch")->value[0] == 0,
	 "second open: the user's settings stay");
  /* a set= line in /riscos/sound/config: each open */
  snprintf (sets[0].name, sizeof sets[0].name, "Headphone Playback Volume");
  snprintf (sets[0].value, sizeof sets[0].value, "3");
  nsets = 1;
  mixer_setup (0);
  check (find (es8316, "Headphone Playback Volume")->value[0] == 3, "a set= line still applies at each open");
  nsets = 0;
  mixer_setup (2);
  check (find (usb, "Headphone Playback Volume")->writes == 0 && find (usb, "Headphone Playback Volume")->value[0] == 7,
	 "the USB card's Headphone Playback Volume untouched");
  mixer_setup (1);
  check (hdmi[0].writes == 0 && hdmi[2].writes == 0, "hdmi-sound's controls untouched");

  char cmd[PATH_MAX + 16];
  snprintf (cmd, sizeof cmd, "rm -rf %s", root);
  if (system (cmd))
    ;
  printf ("sndmixtest: %d passed, %d failed\n", passed, failed);
  return failed != 0;
}
