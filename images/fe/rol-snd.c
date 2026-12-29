/* rol-snd: plays RISC OS's sound on Linux, for the RISC OS for Linux
 * images.
 *
 * RISC OS's SoundDMA (RISC OS Open's, in the port's ROM) fills its buffers
 * through the LinuxAudio module, which writes each one to a FIFO
 * (/run/riscos-sound) as a 12-byte header (magic "RSND", sample rate in Hz,
 * byte count: little-endian words) and the samples (signed 16-bit stereo,
 * left first). This reads the FIFO and plays the sound through the
 * kernel's ALSA interface (/dev/snd/pcmC*D*p: no alsa-lib), resampling when
 * the sound card can't do RISC OS's rate, and packing the samples as IEC958
 * subframes for a card that takes nothing else (a Raspberry Pi's HDMI
 * ports). LinuxAudio keeps about 50 ms
 * ahead, so the card's own pace drives RISC OS's sound.
 *
 * The card: the one named in /riscos/sound/config ("device=" an ALSA card
 * id, as in /proc/asound/cards, or a number; "auto" or nothing for the
 * first of: a USB card, an HDMI port with a screen that takes sound, the
 * headphone socket, any other). Looked at again every second while
 * playing: a USB card plugged in (or a screen with speakers connected)
 * takes over at once, and when the card in use goes, the next best one
 * plays.
 *
 * (riscos-support 1.0.0103-1) RISC OS can also choose the card: a second
 * thread looks at the cards each second and lists the ones that play in
 * /riscos/sound/cards, one line each: a location (8 hex digits, the same
 * each time the card is there: from its USB ids and name), the rates it
 * plays (Hz), a tab and its name ("Cambridge Audio USB Audio 2.0"). The
 * LinuxAudio module (0.12) makes each one a sound controller RISC OS can
 * choose (Configure's Sound), as it comes and goes, and sends a header
 * "RSNC" with the chosen one's location (0: the automatic choice above).
 * Cards that take only 24 or 32-bit samples play too: the samples are
 * widened here.
 *
 *   rol-snd [-f FIFO] [-d CARD] [-v]
 *
 * Copyright (c) 2026 Andrew Youll. MIT licence. */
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

static const char *fifo_path = "/run/riscos-sound";
static const char *config_path = "/riscos/sound/config";
static char want_card[64] = "auto";
static int verbose;

static void
logmsg (const char *fmt, ...)
{
  va_list ap;
  va_start (ap, fmt);
  fprintf (stderr, "rol-snd: ");
  vfprintf (stderr, fmt, ap);
  fputc ('\n', stderr);
  va_end (ap);
}

static int
read_file (const char *p, char *buf, size_t n)
{
  int fd = open (p, O_RDONLY | O_CLOEXEC);
  if (fd < 0)
    return -1;
  ssize_t r = read (fd, buf, n - 1);
  close (fd);
  buf[r > 0 ? r : 0] = 0;
  return r > 0 ? (int) r : 0;
}

static long
mono_ms (void)
{
  struct timespec t;
  clock_gettime (CLOCK_MONOTONIC, &t);
  return t.tv_sec * 1000L + t.tv_nsec / 1000000;
}

/* --- choosing the card ---------------------------------------------------- */

struct card { int num, dev; char id[32], name[96]; int score; };

/* A card's ELD (what its screen says it can play) as an ALSA control.
   The HDMI ports of a Raspberry Pi (vc4-hdmi) and of other ASoC cards
   give it only this way: they have no eld# file in /proc/asound.
   The number of sound formats its screen lists (0: no screen, or one
   without speakers); -1: the card has no ELD control. */
static int
eld_sound (const unsigned char *eld, unsigned n)
{
  unsigned i;
  if (n < 6)
    return 0;
  for (i = 0; i < n && !eld[i]; i++)
    ;
  if (i == n)
    return 0;			/* all zero: no screen there */
  return eld[5] >> 4;		/* the number of sound formats it lists */
}

static int
eld_control (int num)
{
  char p[64];
  static struct snd_ctl_elem_id ids[256];
  struct snd_ctl_elem_list list;
  int found = -1;
  snprintf (p, sizeof p, "/dev/snd/controlC%d", num);
  int fd = open (p, O_RDONLY | O_CLOEXEC | O_NONBLOCK);
  if (fd < 0)
    return -1;
  memset (&list, 0, sizeof list);
  list.space = sizeof ids / sizeof ids[0];
  list.pids = ids;
  if (ioctl (fd, SNDRV_CTL_IOCTL_ELEM_LIST, &list) == 0)
    for (unsigned i = 0; i < list.used; i++)
      {
	struct snd_ctl_elem_info info;
	struct snd_ctl_elem_value v;
	if (ids[i].iface != SNDRV_CTL_ELEM_IFACE_PCM || strcmp ((const char *) ids[i].name, "ELD"))
	  continue;
	memset (&info, 0, sizeof info);
	info.id = ids[i];
	memset (&v, 0, sizeof v);
	v.id = ids[i];
	if (ioctl (fd, SNDRV_CTL_IOCTL_ELEM_INFO, &info) < 0 || info.type != SNDRV_CTL_ELEM_TYPE_BYTES
	    || ioctl (fd, SNDRV_CTL_IOCTL_ELEM_READ, &v) < 0)
	  continue;
	unsigned n = info.count < sizeof v.value.bytes.data ? info.count : sizeof v.value.bytes.data;
	int k = eld_sound (v.value.bytes.data, n);
	if (k > found)
	  found = k;
      }
  close (fd);
  /* in the log, when it changes: this is what decides between an HDMI
     port and the headphone socket */
  static signed char said[32];
  if (num >= 0 && num < 32 && said[num] != found + 2)
    {
      said[num] = found + 2;
      if (found < 0)
	logmsg ("card %d: no ELD to read: can't tell whether its screen plays sound", num);
      else if (found == 0)
	logmsg ("card %d: no screen that plays sound (from its ELD)", num);
      else
	logmsg ("card %d: its screen plays sound (%d format%s in its ELD)", num, found, found == 1 ? "" : "s");
    }
  return found;
}

static int card_headphones (int num);
static int
card_score (int num, const char *id, const char *name)
{
  char p[128], buf[4096];
  if (strstr (name, "USB") || strstr (id, "USB") || strstr (id, "Device"))
    {
      snprintf (p, sizeof p, "/proc/asound/card%d/usbid", num);
      if (access (p, F_OK) == 0)
	return 400;
    }
  if (strstr (id, "hdmi") || strstr (id, "HDMI") || strstr (name, "HDMI"))
    {
      /* an HDMI port with a screen that takes sound: its ELD */
      DIR *d;
      snprintf (p, sizeof p, "/proc/asound/card%d", num);
      if ((d = opendir (p)))
	{
	  struct dirent *e;
	  int present = 0, files = 0;
	  while ((e = readdir (d)))
	    if (!strncmp (e->d_name, "eld#", 4))
	      {
		files++;
		snprintf (p, sizeof p, "/proc/asound/card%d/%s", num, e->d_name);
		/* a screen there that lists sound formats (sad_count above 0:
		   a monitor without speakers has an ELD too, with none) */
		if (read_file (p, buf, sizeof buf) > 0 && strstr (buf, "monitor_present\t\t1"))
		  {
		    char *sc = strstr (buf, "sad_count");
		    if (!sc || atoi (sc + strcspn (sc, "0123456789")) > 0)
		      present = 1;
		  }
	      }
	  closedir (d);
	  /* no eld# file (a Raspberry Pi's HDMI ports): the ELD control */
	  if (!files && eld_control (num) > 0)
	    present = 1;
	  return present ? 300 : 50;
	}
      return eld_control (num) > 0 ? 300 : 50;
    }
  /* the headphone socket: a Pi's (bcm2835 "Headphones"), or (1.0.0112-1)
     a card with a headphone codec (the RockPro64's ES8316, "Analog") */
  if (strstr (id, "Headphones") || strstr (name, "Headphones"))
    return 200;
  if (card_headphones (num))
    return 200;
  return 100;
}

/* the playback device to use: fills c; -1 if there's none */
static int wanted_card (struct card *c);
static uint32_t want_loc;
static int
choose_card (struct card *c)
{
  /* (1.0.0103-1) the card RISC OS chose, if it chose one */
  if (want_loc)
    return wanted_card (c);
  char buf[8192];
  struct card best = { .num = -1, .score = -1 };
  if (read_file ("/proc/asound/pcm", buf, sizeof buf) <= 0)
    return -1;
  /* lines: "00-00: name : name : playback 1 : capture 1" */
  for (char *l = strtok (buf, "\n"); l; l = strtok (NULL, "\n"))
    {
      int num, dev;
      if (sscanf (l, "%d-%d:", &num, &dev) != 2 || !strstr (l, "playback"))
	continue;
      char p[64], id[32] = "", cards[4096] = "", name[96] = "";
      snprintf (p, sizeof p, "/proc/asound/card%d/id", num);
      if (read_file (p, id, sizeof id) > 0)
	id[strcspn (id, "\n")] = 0;
      /* the long name: /proc/asound/cards, " N [id   ]: driver - name" */
      if (read_file ("/proc/asound/cards", cards, sizeof cards) > 0)
	{
	  char key[16];
	  snprintf (key, sizeof key, "%2d [", num);
	  char *k = strstr (cards, key);
	  if (k && (k = strstr (k, " - ")))
	    snprintf (name, sizeof name, "%.*s", (int) strcspn (k + 3, "\n"), k + 3);
	}
      int score;
      if (strcmp (want_card, "auto") && want_card[0])
	score = (!strcmp (want_card, id) || (isdigit ((unsigned char) want_card[0]) && atoi (want_card) == num))
		? 1000 : -1;
      else
	score = card_score (num, id, name);
      score -= dev;			/* device 0 first */
      if (score > best.score)
	{
	  best.num = num;
	  best.dev = dev;
	  best.score = score;
	  snprintf (best.id, sizeof best.id, "%s", id);
	  snprintf (best.name, sizeof best.name, "%s", name);
	}
    }
  if (best.num < 0 || best.score < 0)
    return -1;
  *c = best;
  return 0;
}

#define MAX_SETS 32
static struct { char name[64], value[64]; } sets[MAX_SETS];
static int nsets;

static void
read_config (void)
{
  char buf[1024];
  if (read_file (config_path, buf, sizeof buf) <= 0)
    return;
  nsets = 0;
  for (char *l = strtok (buf, "\r\n"); l; l = strtok (NULL, "\r\n"))
    if (!strncmp (l, "device=", 7))
      snprintf (want_card, sizeof want_card, "%s", l + 7);
    else if (!strncmp (l, "set=", 4) && nsets < MAX_SETS && strrchr (l + 4, '='))
      {
	/* set=Control's name=value */
	char *v = strrchr (l + 4, '=');
	snprintf (sets[nsets].name, sizeof sets[nsets].name, "%.*s", (int) (v - (l + 4)), l + 4);
	snprintf (sets[nsets].value, sizeof sets[nsets].value, "%s", v + 1);
	nsets++;
      }
}

/* while playing: a card the choice now prefers (a USB card plugged in, a
   screen with speakers connected, or another named in the config) */
static struct card playing_card (void);
static int
better_card (void)
{
  struct card now = playing_card (), c;
  read_config ();
  if (now.num < 0)
    return 0;
  if (choose_card (&c))
    return want_loc != 0;	/* RISC OS's choice has gone */
  if (c.num == now.num && c.dev == now.dev)
    return 0;
  /* by name: the one named; auto: only one that scores higher (no
     changing back and forth between equals) */
  if (strcmp (want_card, "auto") && want_card[0])
    return 1;
  return c.score > now.score;
}

/* --- the card's mixer ----------------------------------------------------

   Some sound chips start with their outputs switched off or not joined to
   anything, and stay silent until a program sets their controls: Linux
   distributions restore a saved state for each (alsactl), or set them by
   ALSA's UCM files. This sets the few that matter on the chips of the
   supported machines, the first time each card is opened after rol-snd
   starts (riscos-support 1.0.0112-1: not each time, so that a setting
   made since, with alsamixer say, stays). The values are those of
   Armbian's saved states (packages/blobs/asound.state:
   asound.state.pinebook-pro, .pinebook-next), but for the ES8316's
   headphone amplifier, which is -12 dB here (Armbian's has it at its
   lowest, -48 dB; the Pinebook Pro's speakers are fed from it).

   Each is for a codec (the first word), known by the card's names (id,
   driver, name, long name, mixer name) having that word in them, by its
   PCM's name, or (1.0.0112-1) by its own controls: the RockPro64's ES8316
   is a card called "Analog" (audio-graph-card) whose names don't say what
   it is. So a USB sound device's controls of the same name are left be.
   /riscos/sound/config can add to it or change it, each time the card is
   opened:
     set=Headphone Playback Volume=3
   (a number; on/off; or one of an enumerated control's names). */

/* the codecs: their word, controls only they have (all must be there),
   a word in their PCM's name, and whether the card is a headphone socket
   (for the choice of card: after an HDMI screen that plays sound) */
static const struct codec_kind
{
  const char *tag;
  const char *sig[3];
  const char *pcm;
  int headphones;
} codecs[] = {
  /* Everest ES8316 (sound/soc/codecs/es8316.c): the Pinebook Pro, the
     RockPro64's headphone socket */
  { "es8316", { "Left Headphone Mixer Left DAC Switch", "Headphone Mixer Volume", "ALC Capture Noise Gate Type" },
    "ES8316", 1 },
  /* Allwinner A64's codec (the Pinebook) */
  { "sun50i", { "AIF1 Slot 0 Digital DAC Playback Switch", "Line Out Playback Switch", NULL }, NULL, 0 },
  /* Intel HDA: by the card's names only (driver HDA-Intel) */
  { "hda", { NULL, NULL, NULL }, NULL, 0 },
};
#define NCODECS (int) (sizeof codecs / sizeof codecs[0])

/* which codec a card has: from its names (NAMES: id, driver, name...),
   its PCMs' names (PCMS) and its controls (CTLS, N of them); -1 if none
   of the table's */
static int
codec_of (const char *names, const char *pcms, const char *const *ctls, unsigned n)
{
  for (int c = 0; c < NCODECS; c++)
    {
      if (names && strcasestr (names, codecs[c].tag))
	return c;
      if (pcms && codecs[c].pcm && strcasestr (pcms, codecs[c].pcm))
	return c;
      int have = 0, need = 0;
      for (int k = 0; k < 3 && codecs[c].sig[k]; k++)
	{
	  need++;
	  for (unsigned i = 0; i < n; i++)
	    if (!strcmp (ctls[i], codecs[c].sig[k]))
	      {
		have++;
		break;
	      }
	}
      if (need && have == need)
	return c;
    }
  return -1;
}

static const struct { const char *card, *name, *value; } mixer_defaults[] = {
  /* Everest ES8316 (the Pinebook Pro: its speaker amplifier is fed from
     the headphone output; the RockPro64's headphone socket). Playback goes
     I2S -> DAC Source Mux -> DACs -> the Headphone Mixers' DAC switches
     (off at reset) -> the headphone drivers; the Headphone Muxes choose
     only the analogue input, so they're left be. 0 dB in the DAC and the
     mixer, -12 dB from the headphone amplifier (0 to 3: -48, -24, -12,
     0 dB). The same controls alsa-ucm-conf's es8316 files set. */
  { "es8316", "Left Headphone Mixer Left DAC Switch", "on" },
  { "es8316", "Right Headphone Mixer Right DAC Switch", "on" },
  { "es8316", "Speaker Switch", "on" },
  { "es8316", "DAC Playback Volume", "192" },
  { "es8316", "Headphone Mixer Volume", "11" },
  { "es8316", "Headphone Playback Volume", "2" },
  { "es8316", "DAC Source Mux", "LDATA TO LDAC, RDATA TO RDAC" },
  { "es8316", "Playback Polarity", "Normal" },
  /* Pinebook (Allwinner A64's codec: the speakers are on Line Out) */
  { "sun50i", "AIF1 Slot 0 Digital DAC Playback Switch", "on" },
  { "sun50i", "DAC Playback Switch", "on" },
  { "sun50i", "Line Out Playback Switch", "on" },
  { "sun50i", "Line Out Playback Volume", "28" },
  /* Intel HDA (PCs, and QEMU's intel-hda with hda-duplex): the codecs start
     with the outputs switched off and at nothing, and there is no alsactl
     here to restore a state. The switches that exist on a card are set (a
     laptop has Speaker and Headphone, a desktop Front and Line Out), the
     volumes to about three quarters. */
  { "hda", "Master Playback Switch", "on" },
  { "hda", "Speaker Playback Switch", "on" },
  { "hda", "Headphone Playback Switch", "on" },
  { "hda", "Front Playback Switch", "on" },
  { "hda", "Line Out Playback Switch", "on" },
  { "hda", "PCM Playback Switch", "on" },
  { "hda", "Master Playback Volume", "60" },
  { "hda", "Speaker Playback Volume", "60" },
  { "hda", "Headphone Playback Volume", "60" },
  { "hda", "Front Playback Volume", "60" },
  { "hda", "PCM Playback Volume", "60" },
#ifdef ROL_SND_MIXER_TEST	/* for a test under QEMU with its usb-audio */
  { "usb", "Audio Output Volume Control Playback Volume", "50" },
  { "es8316", "Audio Output Volume Control Playback Switch", "off" },
#endif
};

static int
mixer_set (int fd, const struct snd_ctl_elem_id *id, const char *value)
{
  struct snd_ctl_elem_info info;
  memset (&info, 0, sizeof info);
  info.id = *id;
  if (ioctl (fd, SNDRV_CTL_IOCTL_ELEM_INFO, &info) < 0
      || !(info.access & SNDRV_CTL_ELEM_ACCESS_WRITE) || info.count > 16)
    return -1;
  struct snd_ctl_elem_value v;
  memset (&v, 0, sizeof v);
  v.id = *id;
  int on = !strcasecmp (value, "on") || !strcasecmp (value, "true");
  int off = !strcasecmp (value, "off") || !strcasecmp (value, "false");
  if (info.type == SNDRV_CTL_ELEM_TYPE_BOOLEAN)
    for (unsigned i = 0; i < info.count; i++)
      v.value.integer.value[i] = on ? 1 : off ? 0 : atoi (value) != 0;
  else if (info.type == SNDRV_CTL_ELEM_TYPE_INTEGER)
    {
      long n = on ? info.value.integer.max : off ? info.value.integer.min : atol (value);
      if (n < info.value.integer.min)
	n = info.value.integer.min;
      if (n > info.value.integer.max)
	n = info.value.integer.max;
      for (unsigned i = 0; i < info.count; i++)
	v.value.integer.value[i] = n;
    }
  else if (info.type == SNDRV_CTL_ELEM_TYPE_ENUMERATED)
    {
      unsigned items = info.value.enumerated.items, item = items;
      for (unsigned i = 0; i < items && item == items; i++)
	{
	  struct snd_ctl_elem_info e;
	  memset (&e, 0, sizeof e);
	  e.id = *id;
	  e.value.enumerated.item = i;
	  if (ioctl (fd, SNDRV_CTL_IOCTL_ELEM_INFO, &e) == 0 && !strcasecmp (e.value.enumerated.name, value))
	    item = i;
	}
      if (item == items)
	return -1;
      for (unsigned i = 0; i < info.count; i++)
	v.value.enumerated.item[i] = item;
    }
  else
    return -1;
  return ioctl (fd, SNDRV_CTL_IOCTL_ELEM_WRITE, &v) < 0 ? -1 : 0;
}

/* a card's names (id, driver, name, long name, mixer name), its PCMs'
   names (from /proc/asound/pcm) and its controls (into IDS, SPACE of
   them; the number in *N), from its control device FD */
static void
card_ident (int fd, int num, char *names, size_t namesn, char *pcms, size_t pcmsn,
	    struct snd_ctl_elem_id *ids, unsigned space, unsigned *n)
{
  struct snd_ctl_card_info ci;
  struct snd_ctl_elem_list list;
  char buf[8192], key[16];
  names[0] = pcms[0] = 0;
  *n = 0;
  memset (&ci, 0, sizeof ci);
  if (ioctl (fd, SNDRV_CTL_IOCTL_CARD_INFO, &ci) == 0)
    snprintf (names, namesn, "%.16s %.16s %.32s %.80s %.80s", (char *) ci.id, (char *) ci.driver,
	      (char *) ci.name, (char *) ci.longname, (char *) ci.mixername);
  /* lines: "00-00: ff890000.i2s-ES8316 HiFi ES8316 HiFi-0 : ... : playback 1" */
  snprintf (key, sizeof key, "%02d-", num);
  if (read_file ("/proc/asound/pcm", buf, sizeof buf) > 0)
    {
      size_t used = 0;
      for (char *save, *l = strtok_r (buf, "\n", &save); l; l = strtok_r (NULL, "\n", &save))
	if (!strncmp (l, key, strlen (key)) && used < pcmsn)
	  used += snprintf (pcms + used, pcmsn - used, "%s\n", l);
    }
  memset (&list, 0, sizeof list);
  list.space = space;
  list.pids = ids;
  if (ioctl (fd, SNDRV_CTL_IOCTL_ELEM_LIST, &list) == 0)
    *n = list.used < space ? list.used : space;
}

/* the codec of card NUM (codecs[]): -1 if none of the table's */
static int
card_codec (int num)
{
  char p[64], names[256], pcms[1024];
  static struct snd_ctl_elem_id ids[512];
  static const char *ctls[512];
  unsigned n;
  snprintf (p, sizeof p, "/dev/snd/controlC%d", num);
  int fd = open (p, O_RDONLY | O_CLOEXEC | O_NONBLOCK);
  if (fd < 0)
    return -1;
  card_ident (fd, num, names, sizeof names, pcms, sizeof pcms, ids, 512, &n);
  close (fd);
  for (unsigned i = 0; i < n; i++)
    ctls[i] = (const char *) ids[i].name;
  return codec_of (names, pcms, ctls, n);
}

/* whether card NUM's codec is a headphone socket's */
static int
card_headphones (int num)
{
  int c = card_codec (num);
  return c >= 0 && codecs[c].headphones;
}

/* the default for control NAME on a card with codec CODEC (-1: none
   known) and names NAMES; NULL if none */
static const char *
mixer_default (int codec, const char *names, const char *name)
{
  const char *value = NULL;
  for (size_t k = 0; k < sizeof mixer_defaults / sizeof mixer_defaults[0]; k++)
    if (!strcmp (name, mixer_defaults[k].name)
	&& ((codec >= 0 && !strcmp (mixer_defaults[k].card, codecs[codec].tag))
	    || strcasestr (names, mixer_defaults[k].card)))
      value = mixer_defaults[k].value;
  return value;
}

/* the cards whose defaults have been set since rol-snd started: by their
   names, so a card unplugged and plugged in again isn't set again */
#define MAX_DONE 16
static char mixer_done[MAX_DONE][256];
static int nmixer_done;

static int
mixer_first_time (const char *names)
{
  for (int i = 0; i < nmixer_done; i++)
    if (!strcmp (mixer_done[i], names))
      return 0;
  if (nmixer_done < MAX_DONE)
    snprintf (mixer_done[nmixer_done++], sizeof mixer_done[0], "%s", names);
  return 1;
}

static void
mixer_setup (int card)
{
  char path[64];
  snprintf (path, sizeof path, "/dev/snd/controlC%d", card);
  int fd = open (path, O_RDWR | O_CLOEXEC);
  if (fd < 0)
    return;
  static struct snd_ctl_elem_id ids[512];
  static const char *ctls[512];
  char names[256], pcms[1024];
  unsigned used;
  card_ident (fd, card, names, sizeof names, pcms, sizeof pcms, ids, 512, &used);
  for (unsigned i = 0; i < used; i++)
    ctls[i] = (const char *) ids[i].name;
  int codec = codec_of (names, pcms, ctls, used);
  int first = mixer_first_time (names);
  if (first)
    logmsg ("mixer: card %d (%s): %s%s", card, names, codec >= 0 ? "codec " : "no codec of the table",
	    codec >= 0 ? codecs[codec].tag : "");
  if (used)
    {
      int done = 0;
      for (unsigned i = 0; i < used; i++)
	{
	  const char *name = (const char *) ids[i].name, *value = NULL;
	  if (first)
	    value = mixer_default (codec, names, name);
	  for (int k = 0; k < nsets; k++)
	    if (!strcmp (name, sets[k].name))
	      value = sets[k].value;
	  if (!value)
	    continue;
	  int r = mixer_set (fd, &ids[i], value);
	  if (first || verbose || r)
	    logmsg ("mixer: %s = %s%s", name, value, r ? ": not set" : "");
	  done += r == 0;
	}
      if (done)
	logmsg ("mixer: %d control%s set on card %d", done, done == 1 ? "" : "s", card);
      /* the card's playback volumes and switches as they are now, in the
	 log (riscos-support 1.0.0083-1: George's Pi 4 played to the
	 headphone socket and nothing was heard) */
      /* (1.0.0112-1) when anything was set, or the first time */
      int shown = first || done || verbose ? 0 : 16;
      for (unsigned i = 0; i < used && shown < 16; i++)
	{
	  const char *name = (const char *) ids[i].name;
	  if (!strstr (name, "Playback") && !strstr (name, "Speaker") && !strstr (name, "Headphone")
	      && !strstr (name, "Master"))
	    continue;
	  struct snd_ctl_elem_info info;
	  struct snd_ctl_elem_value v;
	  memset (&info, 0, sizeof info);
	  memset (&v, 0, sizeof v);
	  info.id = ids[i];
	  v.id = ids[i];
	  if (ioctl (fd, SNDRV_CTL_IOCTL_ELEM_INFO, &info) < 0 || ioctl (fd, SNDRV_CTL_IOCTL_ELEM_READ, &v) < 0)
	    continue;
	  char val[96] = "";
	  size_t n = 0;
	  for (unsigned c = 0; c < info.count && c < 8 && n < sizeof val - 24; c++)
	    {
	      if (info.type == SNDRV_CTL_ELEM_TYPE_BOOLEAN)
		n += snprintf (val + n, sizeof val - n, "%s%s", c ? "," : "", v.value.integer.value[c] ? "on" : "off");
	      else if (info.type == SNDRV_CTL_ELEM_TYPE_INTEGER)
		n += snprintf (val + n, sizeof val - n, "%s%ld", c ? "," : "", v.value.integer.value[c]);
	      else if (info.type == SNDRV_CTL_ELEM_TYPE_ENUMERATED)
		n += snprintf (val + n, sizeof val - n, "%s%u", c ? "," : "", v.value.enumerated.item[c]);
	    }
	  if (info.type == SNDRV_CTL_ELEM_TYPE_INTEGER)
	    logmsg ("mixer: card %d: %s = %s (%ld to %ld)", card, name, val,
		    info.value.integer.min, info.value.integer.max);
	  else if (val[0])
	    logmsg ("mixer: card %d: %s = %s", card, name, val);
	  shown++;
	}
    }
  close (fd);
}

/* --- ALSA, through the kernel's interface ------------------------------- */

static struct
{
  int fd;
  unsigned rate;		/* the card's */
  snd_pcm_uframes_t period, buffer;
  struct card card;
  int iec958;			/* the card takes IEC958 subframes only */
  int fmt;			/* (riscos-support 1.0.0103-1) F_* */
  unsigned iec_count;		/* the frame within the block of 192 */
  unsigned char iec_status[24];	/* the channel status sent with them */
} pcm = { .fd = -1 };

/* (riscos-support 1.0.0103-1) The sample formats tried, in order: 16-bit
   (what RISC OS makes), then the wider ones a card may take instead (a
   Cambridge Audio DacMagic Plus takes 24-bit samples only), then IEC958
   subframes (a Raspberry Pi's HDMI ports). The samples are widened here. */
enum { F_S16, F_S32, F_S24_3, F_S24, F_IEC, NFMT };
static const struct { int alsa, bits, bytes; const char *name; } fmts[NFMT] = {
  { SNDRV_PCM_FORMAT_S16_LE, 16, 4, "16-bit" },
  { SNDRV_PCM_FORMAT_S32_LE, 32, 8, "32-bit" },
  { SNDRV_PCM_FORMAT_S24_3LE, 24, 6, "24-bit (3 bytes)" },
  { SNDRV_PCM_FORMAT_S24_LE, 32, 8, "24-bit" },
  { SNDRV_PCM_FORMAT_IEC958_SUBFRAME_LE, 32, 8, "IEC958" },
};

static struct card
playing_card (void)
{
  struct card c = { .num = -1 };
  if (pcm.fd >= 0)
    c = pcm.card;
  return c;
}

static void
mask_one (struct snd_pcm_hw_params *p, int param, unsigned bit)
{
  struct snd_mask *m = &p->masks[param - SNDRV_PCM_HW_PARAM_FIRST_MASK];
  memset (m, 0, sizeof *m);
  m->bits[bit >> 5] |= 1u << (bit & 31);
}

static void
interval (struct snd_pcm_hw_params *p, int param, unsigned min, unsigned max)
{
  struct snd_interval *i = &p->intervals[param - SNDRV_PCM_HW_PARAM_FIRST_INTERVAL];
  i->min = min;
  i->max = max;
  i->openmin = i->openmax = 0;
  i->integer = 0;
  i->empty = 0;
}

static unsigned
interval_value (struct snd_pcm_hw_params *p, int param)
{
  return p->intervals[param - SNDRV_PCM_HW_PARAM_FIRST_INTERVAL].min;
}

static void
any (struct snd_pcm_hw_params *p)
{
  memset (p, 0, sizeof *p);
  for (int i = 0; i <= SNDRV_PCM_HW_PARAM_LAST_MASK - SNDRV_PCM_HW_PARAM_FIRST_MASK; i++)
    memset (&p->masks[i], 0xff, sizeof p->masks[i]);
  for (int i = 0; i <= SNDRV_PCM_HW_PARAM_LAST_INTERVAL - SNDRV_PCM_HW_PARAM_FIRST_INTERVAL; i++)
    interval (p, i + SNDRV_PCM_HW_PARAM_FIRST_INTERVAL, 0, UINT_MAX);
  p->rmask = ~0u;
  p->cmask = 0;
  p->info = ~0u;
}

static void
pcm_close (void)
{
  if (pcm.fd >= 0)
    {
      ioctl (pcm.fd, SNDRV_PCM_IOCTL_DROP);
      close (pcm.fd);
    }
  pcm.fd = -1;
}

/* (riscos-support 1.0.0098-1) The rates the card plays, as 16-bit
   samples or as IEC958 subframes, written to /riscos/sound/rates for the
   LinuxAudio module, which offers RISC OS these as well as its usual ones
   (so a program can choose any rate the card has, and it plays without
   resampling). Checked with HW_REFINE on an open device: nothing is
   set. */
static const char *rates_path = "/riscos/sound/rates";
static const unsigned rate_list[] = { 8000, 11025, 12000, 16000, 22050, 24000, 32000,
  44100, 48000, 64000, 88200, 96000, 176400, 192000, 352800, 384000 };

/* the rates (in LINE, space-separated) a card plays in any of the formats,
   and which formats (bits in *FMASK); the number of rates */
static int
rates_of (int fd, char *line, size_t size, unsigned *fmask)
{
  int n = 0, count = 0;
  line[0] = 0;
  *fmask = 0;
  for (unsigned r = 0; r < sizeof rate_list / sizeof rate_list[0]; r++)
    {
      int any_fmt = 0;
      for (int f = 0; f < NFMT; f++)
	{
	  struct snd_pcm_hw_params hw;
	  any (&hw);
	  mask_one (&hw, SNDRV_PCM_HW_PARAM_ACCESS, SNDRV_PCM_ACCESS_RW_INTERLEAVED);
	  mask_one (&hw, SNDRV_PCM_HW_PARAM_FORMAT, (unsigned) fmts[f].alsa);
	  interval (&hw, SNDRV_PCM_HW_PARAM_CHANNELS, 2, 2);
	  interval (&hw, SNDRV_PCM_HW_PARAM_RATE, rate_list[r], rate_list[r]);
	  if (ioctl (fd, SNDRV_PCM_IOCTL_HW_REFINE, &hw) == 0
	      && hw.intervals[SNDRV_PCM_HW_PARAM_RATE - SNDRV_PCM_HW_PARAM_FIRST_INTERVAL].min <= rate_list[r]
	      && hw.intervals[SNDRV_PCM_HW_PARAM_RATE - SNDRV_PCM_HW_PARAM_FIRST_INTERVAL].max >= rate_list[r])
	    {
	      *fmask |= 1u << f;
	      any_fmt = 1;
	    }
	}
      if (any_fmt)
	n += snprintf (line + n, size - (size_t) n, "%s%u", count++ ? " " : "", rate_list[r]);
    }
  return count;
}

static void
probe_rates (int fd, const struct card *c)
{
  char line[256];
  unsigned fmask;
  if (!rates_of (fd, line, sizeof line, &fmask))
    return;
  /* only when it changes: LinuxAudio reads it when it starts */
  char old[256] = "";
  int f = open (rates_path, O_RDONLY | O_CLOEXEC);
  if (f >= 0)
    {
      ssize_t k = read (f, old, sizeof old - 1);
      old[k > 0 ? k : 0] = 0;
      close (f);
    }
  char want[260];
  snprintf (want, sizeof want, "%s\n", line);
  if (!strcmp (old, want))
    return;
  f = open (rates_path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC | O_NOFOLLOW, 0644);
  if (f >= 0)
    {
      if (write (f, want, strlen (want)) < 0)
	logmsg ("%s: %s", rates_path, strerror (errno));
      close (f);
    }
  logmsg ("card %d (%s) plays at %s Hz (for RISC OS from its next start)", c->num, c->id, line);
}

/* at start: the chosen card's rates, before RISC OS's LinuxAudio starts */
static void
probe_rates_now (void)
{
  struct card c;
  read_config ();
  if (choose_card (&c))
    return;
  char path[64];
  snprintf (path, sizeof path, "/dev/snd/pcmC%dD%dp", c.num, c.dev);
  int fd = open (path, O_RDWR | O_NONBLOCK | O_CLOEXEC);
  if (fd < 0)
    return;
  probe_rates (fd, &c);
  close (fd);
}

/* --- the cards, for RISC OS to choose from (1.0.0103-1) ------------------ */

static const char *cards_path = "/riscos/sound/cards";
struct cinfo
{
  int num, dev;
  char id[32], name[96];
  uint32_t loc, kind;
  char rates[200];
  unsigned fmask;
};
#define MAXC 16
static struct cinfo ctab[MAXC];
static int nctab;
static pthread_mutex_t clock_ = PTHREAD_MUTEX_INITIALIZER;
/* want_loc: RISC OS's choice (a location); 0: automatic */
/* the playing card's rates, from the main thread (the scanner can't open
   a card that's playing) */
static struct { int num, dev; char rates[200]; unsigned fmask; } playing_rates = { -1, -1, "", 0 };

static uint32_t
fnv1a (const char *s, uint32_t h)
{
  for (; *s; s++)
    h = (h ^ (unsigned char) *s) * 16777619u;
  return h;
}

static void
card_names (int num, char *id, size_t idn, char *name, size_t namen, char *usbid, size_t usbn)
{
  char p[64], cards[4096] = "";
  snprintf (p, sizeof p, "/proc/asound/card%d/id", num);
  id[0] = name[0] = usbid[0] = 0;
  if (read_file (p, id, idn) > 0)
    id[strcspn (id, "\n")] = 0;
  snprintf (p, sizeof p, "/proc/asound/card%d/usbid", num);
  if (read_file (p, usbid, usbn) > 0)
    usbid[strcspn (usbid, "\n")] = 0;
  /* the short name: /proc/asound/cards, " N [id   ]: driver - name"; for
     a USB device, the name it gives itself (as *USBDevices shows) */
  if (read_file ("/proc/asound/cards", cards, sizeof cards) > 0)
    {
      char key[16];
      snprintf (key, sizeof key, "%2d [", num);
      char *k = strstr (cards, key);
      if (k && (k = strstr (k, " - ")))
	snprintf (name, namen, "%.*s", (int) strcspn (k + 3, "\n"), k + 3);
    }
  if (!name[0])
    snprintf (name, namen, "%s", id);
}

static void
scan_cards (void)
{
  char buf[8192];
  struct cinfo nl[MAXC];
  int n = 0;
  if (read_file ("/proc/asound/pcm", buf, sizeof buf) < 0)
    buf[0] = 0;
  for (char *save, *l = strtok_r (buf, "\n", &save); l; l = strtok_r (NULL, "\n", &save))
    {
      int num, dev, k;
      if (sscanf (l, "%d-%d:", &num, &dev) != 2 || !strstr (l, "playback"))
	continue;
      for (k = 0; k < n && nl[k].num != num; k++)
	;
      if (k < n)
	{
	  if (dev < nl[k].dev)
	    nl[k].dev = dev;
	  continue;
	}
      if (n == MAXC)
	continue;
      memset (&nl[n], 0, sizeof nl[n]);
      nl[n].num = num;
      nl[n].dev = dev;
      n++;
    }
  /* in card order, so that two of the same kind get the same locations
     each time */
  for (int i = 1; i < n; i++)
    for (int j = i; j > 0 && nl[j].num < nl[j - 1].num; j--)
      {
	struct cinfo t = nl[j];
	nl[j] = nl[j - 1];
	nl[j - 1] = t;
      }
  for (int i = 0; i < n; i++)
    {
      char usbid[32], key[200];
      card_names (nl[i].num, nl[i].id, sizeof nl[i].id, nl[i].name, sizeof nl[i].name,
		  usbid, sizeof usbid);
      /* the location: from what the card is (its USB ids and name, or for
	 a built-in one its id), and how many of the same came before it */
      snprintf (key, sizeof key, "%s|%s", usbid[0] ? usbid : nl[i].id, nl[i].name);
      nl[i].kind = fnv1a (key, 2166136261u);
      int same = 0;
      for (int j = 0; j < i; j++)
	if (nl[j].kind == nl[i].kind)
	  same++;
      uint32_t h = fnv1a ("#", nl[i].kind) + (uint32_t) same * 0x9e3779b9u;
      if (!(h & 0x00ffffffu))
	h = 1;			/* &41000000 is Automatic's */
      nl[i].loc = (h & 0x00ffffffu) | 0x41000000u;	/* HAL: software bus */
    }
  pthread_mutex_lock (&clock_);
  for (int i = 0; i < n; i++)
    {
      struct cinfo *c = &nl[i];
      c->fmask = 0;
      c->rates[0] = 0;
      for (int j = 0; j < nctab; j++)
	if (ctab[j].num == c->num && ctab[j].loc == c->loc && ctab[j].rates[0])
	  {
	    snprintf (c->rates, sizeof c->rates, "%s", ctab[j].rates);
	    c->fmask = ctab[j].fmask;
	  }
      if (!c->rates[0] && playing_rates.num == c->num && playing_rates.dev == c->dev)
	{
	  snprintf (c->rates, sizeof c->rates, "%s", playing_rates.rates);
	  c->fmask = playing_rates.fmask;
	}
    }
  pthread_mutex_unlock (&clock_);
  for (int i = 0; i < n; i++)
    if (!nl[i].rates[0])
      {
	char path[64];
	snprintf (path, sizeof path, "/dev/snd/pcmC%dD%dp", nl[i].num, nl[i].dev);
	int fd = open (path, O_RDWR | O_NONBLOCK | O_CLOEXEC);
	if (fd < 0)
	  continue;		/* busy (playing?): next time */
	rates_of (fd, nl[i].rates, sizeof nl[i].rates, &nl[i].fmask);
	close (fd);
	if (nl[i].rates[0])
	  {
	    char f[96] = "";
	    for (int k = 0, m = 0; k < NFMT; k++)
	      if (nl[i].fmask & (1u << k))
		m += snprintf (f + m, sizeof f - (size_t) m, "%s%s", m ? ", " : "", fmts[k].name);
	    logmsg ("card %d (%s, %s): plays at %s Hz as %s; for RISC OS, controller &%08X",
		    nl[i].num, nl[i].id, nl[i].name, nl[i].rates, f, nl[i].loc);
	  }
      }
  /* the cards that play, for RISC OS */
  char text[MAXC * 320] = "";
  int m = 0;
  for (int i = 0; i < n; i++)
    if (nl[i].rates[0])
      {
	char nm[64];
	snprintf (nm, sizeof nm, "%s", nl[i].name);
	for (char *q = nm; *q; q++)
	  if ((unsigned char) *q < 32)
	    *q = ' ';
	m += snprintf (text + m, sizeof text - (size_t) m, "%08X %s\t%s\n", nl[i].loc, nl[i].rates, nm);
      }
  static char last[MAXC * 320] = "\001";
  if (strcmp (text, last))
    {
      char tmp[128];
      snprintf (tmp, sizeof tmp, "%s.new", cards_path);
      int f = open (tmp, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC | O_NOFOLLOW, 0644);
      if (f >= 0)
	{
	  int ok = write (f, text, strlen (text)) == (ssize_t) strlen (text);
	  close (f);
	  if (ok && rename (tmp, cards_path) == 0)
	    snprintf (last, sizeof last, "%s", text);
	}
      /* gone ones, in the log */
      for (int j = 0; j < nctab; j++)
	{
	  int k;
	  for (k = 0; k < n && nl[k].loc != ctab[j].loc; k++)
	    ;
	  if (k == n && ctab[j].rates[0])
	    logmsg ("card %d (%s) gone", ctab[j].num, ctab[j].name);
	}
    }
  pthread_mutex_lock (&clock_);
  memcpy (ctab, nl, sizeof nl[0] * (size_t) n);
  nctab = n;
  pthread_mutex_unlock (&clock_);
}

static void *
scanner (void *arg)
{
  (void) arg;
  for (;;)
    {
      scan_cards ();
      sleep (1);
    }
  return NULL;
}

/* the card RISC OS chose (want_loc), as a struct card: 0, or -1 if it isn't
   there */
static int
wanted_card (struct card *c)
{
  int r = -1;
  pthread_mutex_lock (&clock_);
  for (int i = 0; i < nctab; i++)
    if (ctab[i].loc == want_loc && ctab[i].rates[0])
      {
	c->num = ctab[i].num;
	c->dev = ctab[i].dev;
	c->score = 1000;
	snprintf (c->id, sizeof c->id, "%s", ctab[i].id);
	snprintf (c->name, sizeof c->name, "%s", ctab[i].name);
	r = 0;
      }
  pthread_mutex_unlock (&clock_);
  return r;
}

/* open the card for RATE (or the nearest it does: pcm.rate) */
static int
pcm_open (unsigned rate)
{
  pcm_close ();
  read_config ();
  static int said_none;
  if (choose_card (&pcm.card))
    {
      if (!said_none++)
	logmsg (want_loc ? "the sound card RISC OS chose (&%08X) isn't there" : "no sound card", want_loc);
      return -1;
    }
  said_none = 0;
  char path[64];
  mixer_setup (pcm.card.num);
  snprintf (path, sizeof path, "/dev/snd/pcmC%dD%dp", pcm.card.num, pcm.card.dev);
  int fd = open (path, O_RDWR | O_CLOEXEC);
  static char said_path[64];
  if (fd < 0)
    {
      /* once (a card taken out is tried for each buffer until the card
	 list catches up, about a second) */
      if (strcmp (said_path, path))
	logmsg ("%s: %s", path, strerror (errno));
      snprintf (said_path, sizeof said_path, "%s", path);
      return -1;
    }
  said_path[0] = 0;
  probe_rates (fd, &pcm.card);
  {
    char line[200];
    unsigned fm;
    if (rates_of (fd, line, sizeof line, &fm))
      {
	pthread_mutex_lock (&clock_);
	playing_rates.num = pcm.card.num;
	playing_rates.dev = pcm.card.dev;
	snprintf (playing_rates.rates, sizeof playing_rates.rates, "%s", line);
	playing_rates.fmask = fm;
	pthread_mutex_unlock (&clock_);
      }
  }
  /* the rates to try: RISC OS's, then the usual ones; in each format in
     turn: 16-bit samples, then the wider ones (a card that takes only
     24-bit), then IEC958 subframes, which is all an HDMI port of a
     Raspberry Pi (vc4-hdmi) takes */
  unsigned tries[] = { rate, 48000, 44100, 32000, 96000 };
  struct snd_pcm_hw_params hw;
  int ok = 0, f;
  for (f = 0; f < NFMT && !ok; f++)
    for (unsigned t = 0; t < sizeof tries / sizeof tries[0] && !ok; t++)
      {
	any (&hw);
	mask_one (&hw, SNDRV_PCM_HW_PARAM_ACCESS, SNDRV_PCM_ACCESS_RW_INTERLEAVED);
	mask_one (&hw, SNDRV_PCM_HW_PARAM_FORMAT, (unsigned) fmts[f].alsa);
	mask_one (&hw, SNDRV_PCM_HW_PARAM_SUBFORMAT, SNDRV_PCM_SUBFORMAT_STD);
	interval (&hw, SNDRV_PCM_HW_PARAM_CHANNELS, 2, 2);
	interval (&hw, SNDRV_PCM_HW_PARAM_SAMPLE_BITS, fmts[f].bits, fmts[f].bits);
	interval (&hw, SNDRV_PCM_HW_PARAM_FRAME_BITS, fmts[f].bits * 2, fmts[f].bits * 2);
	interval (&hw, SNDRV_PCM_HW_PARAM_RATE, tries[t], tries[t]);
	/* about 10 ms periods, 4 to 8 of them */
	unsigned per = tries[t] / 100;
	interval (&hw, SNDRV_PCM_HW_PARAM_PERIOD_SIZE, per / 2, per * 2);
	interval (&hw, SNDRV_PCM_HW_PARAM_PERIODS, 4, 8);
	if (ioctl (fd, SNDRV_PCM_IOCTL_HW_PARAMS, &hw) == 0)
	  ok = 1 + f;
      }
  for (f = 0; f < NFMT && !ok; f++)
    {
      /* let the card choose everything but the format */
      any (&hw);
      mask_one (&hw, SNDRV_PCM_HW_PARAM_ACCESS, SNDRV_PCM_ACCESS_RW_INTERLEAVED);
      mask_one (&hw, SNDRV_PCM_HW_PARAM_FORMAT, (unsigned) fmts[f].alsa);
      interval (&hw, SNDRV_PCM_HW_PARAM_CHANNELS, 2, 2);
      if (ioctl (fd, SNDRV_PCM_IOCTL_HW_PARAMS, &hw) == 0)
	ok = 1 + f;
    }
  if (!ok)
    {
      logmsg ("%s won't take stereo as 16, 24 or 32-bit samples or as IEC958: %s",
	      path, strerror (errno));
      close (fd);
      return -1;
    }
  pcm.fmt = ok - 1;
  pcm.iec958 = pcm.fmt == F_IEC;
  pcm.rate = interval_value (&hw, SNDRV_PCM_HW_PARAM_RATE);
  pcm.period = interval_value (&hw, SNDRV_PCM_HW_PARAM_PERIOD_SIZE);
  pcm.buffer = interval_value (&hw, SNDRV_PCM_HW_PARAM_BUFFER_SIZE);
  if (pcm.iec958)
    {
      /* channel status: consumer, PCM, no emphasis, original, the rate */
      memset (pcm.iec_status, 0, sizeof pcm.iec_status);
      pcm.iec_status[1] = 0x82;
      pcm.iec_status[3] = pcm.rate == 44100 ? 0x00 : pcm.rate == 48000 ? 0x02
	: pcm.rate == 32000 ? 0x03 : pcm.rate == 96000 ? 0x0a
	: pcm.rate == 88200 ? 0x08 : pcm.rate == 176400 ? 0x0c
	: pcm.rate == 192000 ? 0x0e : pcm.rate == 24000 ? 0x06
	: pcm.rate == 22050 ? 0x04 : 0x01 /* not said */;
      pcm.iec_count = 0;
    }

  struct snd_pcm_sw_params sw;
  memset (&sw, 0, sizeof sw);
  sw.tstamp_mode = SNDRV_PCM_TSTAMP_NONE;
  sw.period_step = 1;
  sw.avail_min = pcm.period;
  sw.start_threshold = pcm.period * 2;
  sw.stop_threshold = pcm.buffer;
  sw.silence_threshold = 0;
  sw.silence_size = 0;
  sw.boundary = pcm.buffer;
  while (sw.boundary * 2 <= LONG_MAX - pcm.buffer)
    sw.boundary *= 2;
  if (ioctl (fd, SNDRV_PCM_IOCTL_SW_PARAMS, &sw))
    logmsg ("sw params: %s", strerror (errno));
  if (ioctl (fd, SNDRV_PCM_IOCTL_PREPARE))
    logmsg ("prepare: %s", strerror (errno));
  pcm.fd = fd;
  logmsg ("playing on card %d (%s, %s) device %d at %u Hz as %s samples (RISC OS: %u Hz), period %lu, buffer %lu",
	  pcm.card.num, pcm.card.id, pcm.card.name, pcm.card.dev, pcm.rate,
	  fmts[pcm.fmt].name, rate,
	  (unsigned long) pcm.period, (unsigned long) pcm.buffer);
  return 0;
}

/* write FRAMES frames of SIZE bytes each; 0, or -1 with the card closed */
static int
pcm_write_raw (const void *buf, unsigned frames, unsigned size)
{
  const char *s = buf;
  while (frames && pcm.fd >= 0)
    {
      struct snd_xferi x = { .buf = (void *) s, .frames = frames };
      if (ioctl (pcm.fd, SNDRV_PCM_IOCTL_WRITEI_FRAMES, &x) == 0)
	{
	  s += size * x.result;
	  frames -= (unsigned) x.result;
	  continue;
	}
      if (errno == EPIPE || errno == ESTRPIPE)
	{
	  /* an underrun (RISC OS was late, or had stopped): start again */
	  if (verbose)
	    logmsg ("underrun");
	  ioctl (pcm.fd, SNDRV_PCM_IOCTL_PREPARE);
	  continue;
	}
      if (errno == EINTR || errno == EAGAIN)
	continue;
      logmsg ("write: %s", strerror (errno));
      pcm_close ();
    }
  return pcm.fd >= 0 ? 0 : -1;
}

/* 16-bit stereo as IEC958 subframes (ALSA's IEC958_SUBFRAME_LE: preamble
   in bits 0 to 3, the sample in 4 to 27, validity 28, user data 29,
   channel status 30, parity of 4 to 30 in 31). OUT holds 2 * FRAMES. */
static void
iec958_pack (const int16_t *s, unsigned frames, uint32_t *out)
{
  for (unsigned i = 0; i < 2 * frames; i++)
    {
      unsigned c = pcm.iec_count;
      uint32_t d = ((uint32_t) (uint16_t) s[i]) << 12;
      if (pcm.iec_status[c >> 3] & (1 << (c & 7)))
	d |= 0x40000000;
      if (__builtin_parity (d))
	d |= 0x80000000;
      if (i & 1)
	{
	  d |= 0x4;		/* the second subframe of a frame */
	  pcm.iec_count = (c + 1) % 192;
	}
      else
	d |= c ? 0x2 : 0x8;	/* the first; 8 starts a block */
      out[i] = d;
    }
}

/* (1.0.0103-1) 16-bit samples widened for a card that wants more: OUT
   holds FRAMES frames in format F (S32, S24_3 or S24) */
static void
widen (int f, const int16_t *s, unsigned frames, unsigned char *out)
{
  for (unsigned i = 0; i < 2 * frames; i++)
    {
      int32_t v = s[i];
      if (f == F_S32)
	((uint32_t *) out)[i] = (uint32_t) v << 16;
      else if (f == F_S24)
	((uint32_t *) out)[i] = (uint32_t) (v * 256);	/* sign-extended to 32 bits */
      else			/* F_S24_3: three bytes, little-endian */
	{
	  uint32_t u = (uint32_t) v << 8;
	  out[3 * i] = (unsigned char) u;
	  out[3 * i + 1] = (unsigned char) (u >> 8);
	  out[3 * i + 2] = (unsigned char) (u >> 16);
	}
    }
}

static void
pcm_write (const int16_t *s, unsigned frames)
{
  if (pcm.fmt == F_S16)
    {
      pcm_write_raw (s, frames, 4);
      return;
    }
  static uint32_t sub[2 * 1024];
  while (frames && pcm.fd >= 0)
    {
      unsigned n = frames > 1024 ? 1024 : frames;
      if (pcm.fmt == F_IEC)
	iec958_pack (s, n, sub);
      else
	widen (pcm.fmt, s, n, (unsigned char *) sub);
      if (pcm_write_raw (sub, n, (unsigned) fmts[pcm.fmt].bytes))
	return;
      s += 2 * n;
      frames -= n;
    }
}

/* --- resampling (linear), when the card can't do RISC OS's rate -------- */

static struct
{
  unsigned from, to;
  uint64_t pos;			/* in 1/65536 input frames */
  int16_t last[2];
} rs;

static unsigned
resample (const int16_t *in, unsigned n, int16_t *out, unsigned max)
{
  unsigned o = 0;
  uint64_t step = ((uint64_t) rs.from << 16) / rs.to;
  /* position 0 is the last frame of the previous buffer */
  while (o < max)
    {
      uint64_t i = rs.pos >> 16;
      if (i >= n)
	break;
      unsigned f = (unsigned) (rs.pos & 0xffff);
      for (int c = 0; c < 2; c++)
	{
	  int a = i == 0 ? rs.last[c] : in[2 * (i - 1) + c];
	  int b = in[2 * i + c];
	  out[2 * o + c] = (int16_t) (a + ((b - a) * (int) f >> 16));
	}
      o++;
      rs.pos += step;
    }
  rs.pos -= (uint64_t) n << 16;
  rs.last[0] = in[2 * (n - 1)];
  rs.last[1] = in[2 * (n - 1) + 1];
  return o;
}

/* --- main -------------------------------------------------------------- */

static int
read_all (int fd, void *buf, size_t n)
{
  size_t done = 0;
  while (done < n)
    {
      ssize_t r = read (fd, (char *) buf + done, n - done);
      if (r == 0)
	return 0;
      if (r < 0)
	{
	  if (errno == EINTR)
	    continue;
	  return -1;
	}
      done += (size_t) r;
    }
  return 1;
}

int
main (int argc, char **argv)
{
  int opt;
  while ((opt = getopt (argc, argv, "f:d:c:v")) != -1)
    switch (opt)
      {
      case 'f': fifo_path = optarg; break;
      case 'c': config_path = optarg; break;
      case 'd': snprintf (want_card, sizeof want_card, "%s", optarg); config_path = "/nonexistent"; break;
      case 'v': verbose = 1; break;
      default:
	fprintf (stderr, "usage: rol-snd [-f FIFO] [-d CARD] [-c CONFIG] [-v]\n");
	return 2;
      }
  signal (SIGPIPE, SIG_IGN);
  struct stat st;
  if (stat (fifo_path, &st) || !S_ISFIFO (st.st_mode))
    {
      unlink (fifo_path);
      if (mkfifo (fifo_path, 0666))
	{
	  logmsg ("%s: %s", fifo_path, strerror (errno));
	  return 1;
	}
    }
  chmod (fifo_path, 0666);
  probe_rates_now ();
  pthread_t th;
  if (pthread_create (&th, NULL, scanner, NULL))
    logmsg ("can't start the card list: %s", strerror (errno));
  static int16_t buf[65536], out[3 * 65536];
  unsigned cur_rate = 0;
  long last_look = mono_ms ();
  /* how loud what RISC OS sends is, in the log: every 5 s for the first
     minute of playing, then when it goes silent or stops being (from
     riscos-support 1.0.0083-1) */
  long level_from = mono_ms (), level_start = level_from;
  int level_peak = 0, level_reports = 0, level_was = -1;
  for (;;)
    {
      /* wait for RISC OS (LinuxAudio opens the FIFO when sound starts) */
      int fd = open (fifo_path, O_RDONLY | O_CLOEXEC);
      if (fd < 0)
	{
	  logmsg ("%s: %s", fifo_path, strerror (errno));
	  sleep (1);
	  continue;
	}
      if (verbose)
	logmsg ("RISC OS connected");
      for (;;)
	{
	  uint32_t h[4];
	  if (read_all (fd, h, 12) <= 0)
	    break;
	  /* "RSND": rate, bytes; (1.0.0103-1) "RSNC": also the card RISC
	     OS chose (a location from /riscos/sound/cards; 0: automatic) */
	  uint32_t loc = 0;
	  if (h[0] == 0x434E5352)
	    {
	      if (read_all (fd, &h[3], 4) <= 0)
		break;
	      loc = h[3];
	    }
	  else if (h[0] != 0x444E5352)
	    h[2] = ~0u;
	  if (h[2] > sizeof buf || (h[2] & 3))
	    {
	      logmsg ("bad stream from RISC OS: starting again");
	      break;
	    }
	  if (loc != want_loc)
	    {
	      want_loc = loc;
	      if (loc)
		logmsg ("RISC OS chose sound card &%08X", loc);
	      else
		logmsg ("RISC OS chose the automatic choice of sound card");
	      pcm_close ();
	    }
	  if (read_all (fd, buf, h[2]) <= 0)
	    break;
	  unsigned frames = h[2] / 4;
	  if (h[1] != cur_rate || pcm.fd < 0)
	    {
	      cur_rate = h[1];
	      if (pcm_open (cur_rate))
		{
		  /* no card: read on (RISC OS then runs at the FIFO's pace,
		     which is as fast as it can: so wait a little) */
		  usleep (frames * 1000000ull / (cur_rate ? cur_rate : 48000));
		  continue;
		}
	      rs.from = cur_rate;
	      rs.to = pcm.rate;
	      rs.pos = 0;
	      rs.last[0] = rs.last[1] = 0;
	    }
	  for (unsigned k = 0; k < frames * 2; k++)
	    {
	      int a = ((int16_t *) buf)[k];
	      if (a < 0)
		a = -a;
	      if (a > level_peak)
		level_peak = a;
	    }
	  if (mono_ms () - level_from >= 5000)
	    {
	      int sound = level_peak > 16;
	      if (mono_ms () - level_start < 60000 || sound != level_was)
		if (level_reports++ < 200)
		  logmsg ("loudest from RISC OS in the last 5 s: %d of 32767%s", level_peak,
			  sound ? "" : " (silence)");
	      level_was = sound;
	      level_peak = 0;
	      level_from = mono_ms ();
	    }
	  if (pcm.rate == cur_rate)
	    pcm_write (buf, frames);
	  else
	    {
	      unsigned n = resample (buf, frames, out, sizeof out / 4);
	      pcm_write (out, n);
	    }
	  /* each second: a better card? then it plays from the next buffer */
	  long t = mono_ms ();
	  if (t - last_look >= 1000)
	    {
	      last_look = t;
	      if (pcm.fd >= 0 && better_card ())
		{
		  logmsg ("another sound card is preferred now: changing to it");
		  pcm_close ();
		}
	    }
	}
      close (fd);
      /* RISC OS stopped its sound (or went): let the card stop */
      pcm_close ();
      cur_rate = 0;
      if (verbose)
	logmsg ("RISC OS disconnected");
    }
}
