/* init for the RISC OS for Linux UTM image: mounts the usual file
 * systems, runs RISC OS full screen (rol-fb + qemu-arm-riscos + the
 * port's ROM, HardDisc4 from /riscos/HardDisc4), and powers the machine
 * off when RISC OS ends (Shutdown in the Task manager's menu).
 *
 * Copyright (c) 2026 Andrew Youll. MIT licence. */
#define _GNU_SOURCE
#include <sys/statfs.h>
#include <sys/utsname.h>
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/reboot.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <dirent.h>
#include <net/if.h>
#include <net/route.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <stdint.h>
#include <limits.h>
static int net_time (const char *dns, int quiet);
static int nogrow;
static void splash (const char *what);
static char fat_dev[96];
static pid_t fat_logs_pid;	/* the child copying the logs to the FAT partition */

/* "Raspberry Pi 5 Model B Rev 1.0" etc., the PC's DMI vendor and product
   name, or "" (a VM without either) */
static char model[128];

/* The serial console for messages: ttyAMA0 (a Pi's UART) unless the kernel
   command line says rol.console=ttyS0 (or another device), or has no
   ttyAMA0 and its last console=ttyXXX[,speed] names one (a PC). Build with
   -DROL_CONSOLE='"/dev/ttyS0"' to change the default. */
#ifndef ROL_CONSOLE
#define ROL_CONSOLE "/dev/ttyAMA0"
#endif
static char console_dev[64] = ROL_CONSOLE;

static void
console_init (void)
{
  char cb[2048];
  int fd = open ("/proc/cmdline", O_RDONLY | O_CLOEXEC);
  ssize_t n = fd >= 0 ? read (fd, cb, sizeof cb - 1) : -1;
  if (fd >= 0)
    close (fd);
  if (n <= 0)
    return;
  cb[n] = 0;
  /* no serial port of the default name: nowhere, unless the command line
     names a serial console (below) */
  if (access (ROL_CONSOLE, F_OK) != 0)
    console_dev[0] = 0;
  int forced = 0;
  for (char *w = strtok (cb, " \t\r\n"); w; w = strtok (NULL, " \t\r\n"))
    {
      const char *name = NULL;
      if (!strncmp (w, "rol.console=", 12))
	{
	  name = w + 12;
	  forced = 1;
	}
      /* (riscos-support 1.0.0115-1) a serial console only: console=tty0
	 or tty1 (a screen's text console: the generic kernel's built-in
	 command line has only console=tty0) made RISC OS's and rol-fb's
	 messages ("rol-fb: mode 1920x1080, 32 bpp...") land on the screen,
	 over the start-up and shutdown screens */
      else if (!forced && !strncmp (w, "console=tty", 11)
	       && !(w[11] >= '0' && w[11] <= '9')
	       && access (ROL_CONSOLE, F_OK) != 0)
	name = w + 8;
      if (name)
	{
	  size_t l = strcspn (name, ",");
	  if (l && l < 40)
	    snprintf (console_dev, sizeof console_dev, "/dev/%.*s", (int) l, name);
	}
    }
}

static void
read_model (void)
{
  int fd = open ("/proc/device-tree/model", O_RDONLY | O_CLOEXEC);
  if (fd >= 0)
    {
      ssize_t n = read (fd, model, sizeof model - 1);
      model[n > 0 ? n : 0] = 0;
      close (fd);
      return;
    }
  /* no device tree: a PC (or a VM with DMI): "vendor product" */
  char v[64] = "", pn[64] = "";
  static const char *const f[] = { "/sys/class/dmi/id/sys_vendor",
				   "/sys/class/dmi/id/product_name" };
  char *o[] = { v, pn };
  for (int i = 0; i < 2; i++)
    {
      fd = open (f[i], O_RDONLY | O_CLOEXEC);
      if (fd < 0)
	continue;
      ssize_t n = read (fd, o[i], 63);
      close (fd);
      o[i][n > 0 ? n : 0] = 0;
      o[i][strcspn (o[i], "\r\n")] = 0;
    }
  if (v[0] || pn[0])
    snprintf (model, sizeof model, "%s%s%s", v, v[0] && pn[0] ? " " : "", pn);
}

/* ROL$VideoCore in RISC OS: 1 on a Pi whose VideoCore decodes H.264 for
   RISC OS programs (the VideoCore stand-ins VCHIQ, BCMSupport and PCI:
   ReelHWAccel's decoding for Reel, Matinee and FFmpeg), 0 elsewhere.
   From the chip in the device tree's compatible list: BCM2835/6/7 (Pi 1
   to 3, Zero 2) and BCM2711 (Pi 4, 400, CM4). The Pi 5 and CM5 (BCM2712)
   have a /dev/vchiq too, but no H.264 decoder, and VCHIQ won't load
   there. TestBed loads the stand-ins unless this is 0 (and Linux has a
   /dev/vchiq), so an older init (no variable) loads them as before. */
static void
video_core (void)
{
  static const char *const chips[] = {
    "brcm,bcm2835", "brcm,bcm2836", "brcm,bcm2837", "brcm,bcm2711"
  };
  char c[512];
  int vc = 0;
  int fd = open ("/proc/device-tree/compatible", O_RDONLY | O_CLOEXEC);
  ssize_t n = fd >= 0 ? read (fd, c, sizeof c - 1) : -1;
  if (fd >= 0)
    close (fd);
  if (n > 0)
    {
      c[n] = 0;
      /* NUL-separated strings */
      for (char *s = c; s < c + n && !vc; s += strlen (s) + 1)
	for (unsigned i = 0; i < sizeof chips / sizeof *chips; i++)
	  if (strcmp (s, chips[i]) == 0)
	    vc = 1;
    }
  setenv ("RISC_OS_ROL_VideoCore", vc ? "1" : "0", 1);
}

/* Switch off or restart (HOW is RB_POWER_OFF or RB_AUTOBOOT) with the
   root file system clean. Everything still running (rol-fb, rol-usbd,
   dhcp, Updates' apt...) gets SIGTERM, then after up to 3 s SIGKILL, so
   that nothing holds a file open for writing or a deleted file open; then
   the root is remounted read-only, which writes back the journal and the
   orphan list. Before this, sync then reboot left the root marked in use
   and every boot after a Ctrl+Break or a restart spent ~14 s on ext4
   journal recovery ("orphan inodes deleted, recovery complete"). */
/* USB discs and cards that rol-usbd mounted under /riscos/media: unmount
   them (their data is written back first), the latest first */
static void
media_umount_all (void)
{
  char mp[64][256];
  int n = 0;
  FILE *f = fopen ("/proc/mounts", "re");
  char line[1024];
  while (f && fgets (line, sizeof line, f) && n < 64)
    {
      char dev[256], dir[256];
      if (sscanf (line, "%255s %255s", dev, dir) == 2 && !strncmp (dir, "/riscos/media/", 14))
	snprintf (mp[n++], sizeof mp[0], "%s", dir);
    }
  if (f)
    fclose (f);
  while (n > 0)
    if (umount (mp[--n]))
      umount2 (mp[n], MNT_DETACH);
}

static void fat_logs_stop (void);
static void fat_umount_all (void);
static void loader_keep_cmos (void);
static void loader_put_cmos (void);

/* How each session ended, so that one that ended unexpectedly can be told
   from one that didn't, afterwards: /riscos/session.txt says "running"
   while RISC OS runs, and how it ended when Linux switches off or
   restarts. At the next start (previous_session) that goes in
   /riscos/previous-end.txt, and the last session's logs are kept as
   log.prev.txt and kernel-log.prev.txt (all copied to the FAT partition's
   LOGS too): still "running" means the machine stopped without Linux
   seeing it (the power, a reset of the board, a hang). */
static const char *end_reason;

static void
session_write (const char *text)
{
  int fd = open ("/riscos/session.txt", O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW | O_CLOEXEC, 0644);
  if (fd < 0)
    return;
  char buf[256];
  struct timespec up;
  clock_gettime (CLOCK_BOOTTIME, &up);
  time_t now = time (NULL);
  struct tm tm;
  gmtime_r (&now, &tm);
  int n = snprintf (buf, sizeof buf, "%s (%04d-%02d-%02d %02d:%02d:%02d UTC, %ld s after the start)\n",
		    text, tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour,
		    tm.tm_min, tm.tm_sec, (long) up.tv_sec);
  if (write (fd, buf, n) < 0) { }
  fsync (fd);
  close (fd);
}

static void
previous_session (void)
{
  char old[256] = "";
  int fd = open ("/riscos/session.txt", O_RDONLY | O_CLOEXEC);
  if (fd >= 0)
    {
      ssize_t n = read (fd, old, sizeof old - 1);
      old[n > 0 ? n : 0] = 0;
      close (fd);
    }
  if (old[0])
    {
      int out = open ("/riscos/previous-end.txt", O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW | O_CLOEXEC, 0644);
      if (out >= 0)
	{
	  const char *why = !strncmp (old, "running", 7)
	    ? "The last session ended without Linux switching off or restarting"
	      " (the power went or dipped, the board was reset, or it hung):\n"
	    : "The last session ended normally:\n";
	  if (write (out, why, strlen (why)) < 0 || write (out, old, strlen (old)) < 0) { }
	  close (out);
	}
    }
  rename ("/riscos/log.txt", "/riscos/log.prev.txt");
  rename ("/riscos/kernel-log.txt", "/riscos/kernel-log.prev.txt");
  session_write ("running");
}

static void
machine_off (int how)
{
  session_write (end_reason ? end_reason
		 : how == RB_AUTOBOOT ? "ended: Linux restarted the machine"
		 : "ended: Linux switched the machine off");
  fat_logs_stop ();
  sync ();
  kill (-1, SIGTERM);
  for (int i = 0; i < 30; i++)
    {
      while (waitpid (-1, NULL, WNOHANG) > 0)
	;
      if (kill (-1, 0) < 0 && errno == ESRCH)
	break;
      usleep (100000);
    }
  kill (-1, SIGKILL);
  while (waitpid (-1, NULL, WNOHANG) > 0)
    ;
  usleep (100000);
  while (waitpid (-1, NULL, WNOHANG) > 0)
    ;
  sync ();
  /* anything mounted under /run (the FAT boot partition for the logs, a
     Windows partition), then the root. A real unmount, so the FAT
     partition is marked clean before the restart: a lazy one could still
     be pending when reboot() is called, which leaves the partition marked
     "not properly unmounted" for good (Linux doesn't clear that mark) */
  loader_keep_cmos ();
  fat_umount_all ();
  loader_put_cmos ();
  if (umount ("/run/win"))
    umount2 ("/run/win", MNT_DETACH);
  /* USB discs and cards (rol-usbd mounts them in /riscos/media) */
  media_umount_all ();
  if (mount (NULL, "/", NULL, MS_REMOUNT | MS_RDONLY, NULL) < 0)
    sync ();
  reboot (how);
}

static int splash_on;

static void
say (const char *fmt, const char *a)
{
  char buf[512];
  int n = snprintf (buf, sizeof buf, fmt, a);
  const char *outs[] = { console_dev, "/dev/tty1" };
  for (int i = 0; i < (splash_on ? 1 : 2); i++)
    {
      int fd = open (outs[i], O_WRONLY | O_NOCTTY | O_CLOEXEC);
      if (fd >= 0)
	{
	  if (write (fd, buf, n) < 0) { }
	  close (fd);
	}
    }
}

static void
show_log (void)
{
  char buf[4096];
  int fd = open ("/riscos/log.txt", O_RDONLY | O_CLOEXEC);
  if (fd < 0)
    return;
  off_t end = lseek (fd, 0, SEEK_END);
  lseek (fd, end > 3000 ? end - 3000 : 0, SEEK_SET);
  ssize_t n = read (fd, buf, sizeof buf - 1);
  close (fd);
  if (n > 0)
    {
      buf[n] = 0;
      say ("%s\n", buf);
    }
}


/* --- driver modules: rol-modd loads the ones the hardware asks for (USB and
   PCI Wi-Fi and Ethernet adapters, mobile broadband sticks), now and as
   things are plugged in. Its start-up pass is waited for (up to 10
   seconds), so an adapter that is already in has its interface before the
   network starts. */
static void
modules_up (void)
{
  if (access ("/opt/riscos/rol-modd", X_OK))
    return;
  if (mkdir ("/riscos/modules", 0755) == 0)
    {
      /* RISC OS's user owns /riscos: the two lists are theirs to edit */
      struct stat st;
      if (stat ("/riscos", &st) == 0 && chown ("/riscos/modules", st.st_uid, st.st_gid)) { }
    }
  pid_t p = fork ();
  if (p == 0)
    {
      int null = open ("/dev/null", O_RDWR);
      dup2 (null, 0);
      dup2 (null, 1);
      dup2 (null, 2);
      execl ("/opt/riscos/rol-modd", "rol-modd", "-1", (char *) NULL);
      _exit (127);
    }
  for (int i = 0; p > 0 && i < 100; i++)
    {
      if (waitpid (p, NULL, WNOHANG) != 0)
        break;
      usleep (100000);
    }
  /* and the one that stays, for what is plugged in later (it looks at
     everything again first, so nothing between the two is missed) */
  if (fork () == 0)
    {
      int null = open ("/dev/null", O_RDWR);
      dup2 (null, 0);
      dup2 (null, 1);
      dup2 (null, 2);
      setsid ();
      execl ("/opt/riscos/rol-modd", "rol-modd", (char *) NULL);
      _exit (127);
    }
}


/* --- network: rol-netd, which RISC OS's Configure plug-in (Linux network)
   controls through /riscos/net/config and reads /riscos/net/status from */
static void
network_up (void)
{
  /* RISC OS has no privileged ports: its programs bind to any port, such
     as LanManFS's NetBIOS name service on UDP 137 (George: "server can't
     be found" from LanManFS, which works on native RISC OS). Linux keeps
     ports below 1024 for root, and RISC OS runs as "riscos". */
  int pf = open ("/proc/sys/net/ipv4/ip_unprivileged_port_start", O_WRONLY | O_CLOEXEC);
  if (pf >= 0)
    {
      if (write (pf, "0\n", 2) != 2)
	say ("Can't open ports below 1024 to RISC OS: %s\n", strerror (errno));
      close (pf);
    }
  pid_t p = fork ();
  if (p == 0)
    {
      int null = open ("/dev/null", O_RDWR);
      dup2 (null, 0);
      dup2 (null, 1);
      dup2 (null, 2);
      setsid ();
      execl ("/opt/riscos/rol-netd", "rol-netd", (char *) NULL);
      _exit (127);
    }
  if (p < 0)
    return;
  /* wait (up to 12 seconds) for an address, so RISC OS starts with its
     name servers; a wired link takes a moment to come up, Wi-Fi longer */
  char buf[2048] = "", state[32] = "", dns[100] = "", addr[32] = "", domain[64] = "", ifn[32] = "";
  for (int i = 0; i < 24; i++)
    {
      usleep (500000);
      int fd = open ("/riscos/net/status", O_RDONLY | O_CLOEXEC);
      if (fd < 0)
	continue;
      ssize_t n = read (fd, buf, sizeof buf - 1);
      close (fd);
      buf[n > 0 ? n : 0] = 0;
      state[0] = dns[0] = addr[0] = domain[0] = ifn[0] = 0;
      for (char *l = strtok (buf, "\n"); l; l = strtok (NULL, "\n"))
	{
	  if (!strncmp (l, "interface=", 10)) snprintf (ifn, sizeof ifn, "%s", l + 10);
	  if (!strncmp (l, "state=", 6)) snprintf (state, sizeof state, "%s", l + 6);
	  if (!strncmp (l, "dns=", 4)) snprintf (dns, sizeof dns, "%s", l + 4);
	  if (!strncmp (l, "address=", 8)) snprintf (addr, sizeof addr, "%s", l + 8);
	  if (!strncmp (l, "domain=", 7)) snprintf (domain, sizeof domain, "%s", l + 7);
	}
      if (!strcmp (state, "configured") || !strcmp (state, "off")
	  || !strcmp (state, "nointerface") || (i >= 8 && !strcmp (state, "nolink")))
	break;
    }
  if (addr[0])
    say ("Network: %s", addr);
  else
    say ("Network: %s (no address yet)", state[0] ? state : "starting");
  if (dns[0])
    {
      say (", DNS %s", dns);
      /* RISC OS's Resolver reads Inet$Resolvers (servers separated by spaces) */
      setenv ("RISC_OS_Inet_Resolvers", dns, 1);
    }
  /* and DHCP's domain name, as RISC OS's own DHCP sets it: the Resolver
     adds it to a name it can't find (with none, "localhost") */
  if (domain[0])
    setenv ("RISC_OS_Inet_LocalDomain", domain, 1);
  /* and the interface in use, as InetSetup sets Inet$EtherType to the
     network driver on native RISC OS: LanManFS asks for its address by
     this name (without it, "_default_", which Linux doesn't have, so
     LanManFS's NetBIOS over IP never started). rol-netd gives the
     interface it uses the alternative name "rol0" and moves it when it
     moves (Wi-Fi to a cable), so the name, like a native driver's, stays
     the same; the interface's own name if that didn't work. */
  if (ifn[0])
    setenv ("RISC_OS_Inet_EtherType", if_nametoindex ("rol0") ? "rol0" : ifn, 1);
  say ("\n", "");
  if (dns[0] && addr[0])
    {
      splash ("Setting the clock from the internet");
      net_time (dns, 0);
    }
}

/* --- the time from the network (SNTP), before RISC OS starts: a machine
   whose real-time clock isn't kept (the Dev Kit has no clock battery, and
   reads the offset Windows last left) would otherwise start days out.
   pool.ntp.org through the first name server; 2 s per try at most. */
static int
udp_ask (unsigned ip, int port, const void *q, int qn, void *r, int rn)
{
  int s = socket (AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0);
  if (s < 0)
    return -1;
  struct timeval tv = { 2, 0 };
  setsockopt (s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
  struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons (port),
			   .sin_addr.s_addr = ip };
  int n = -1;
  if (sendto (s, q, qn, 0, (struct sockaddr *) &a, sizeof a) == qn)
    n = recv (s, r, rn, 0);
  close (s);
  return n;
}

static unsigned
dns_a (unsigned server, const char *name)
{
  unsigned char q[512], r[512];
  int n = 0;
  q[n++] = 0x52; q[n++] = 0x4f;			/* id */
  q[n++] = 1; q[n++] = 0;			/* recursion desired */
  q[n++] = 0; q[n++] = 1;			/* one question */
  for (int i = 0; i < 6; i++)
    q[n++] = 0;
  for (const char *p = name; *p; )
    {
      const char *d = strchr (p, '.');
      int l = d ? d - p : (int) strlen (p);
      q[n++] = l;
      memcpy (q + n, p, l);
      n += l;
      p += l + (d ? 1 : 0);
    }
  q[n++] = 0;
  q[n++] = 0; q[n++] = 1;			/* A */
  q[n++] = 0; q[n++] = 1;			/* IN */
  int m = udp_ask (server, 53, q, n, r, sizeof r);
  if (m < 12 || r[0] != 0x52 || r[1] != 0x4f || (r[3] & 15))
    return 0;
  int an = r[6] << 8 | r[7], o = 12;
  for (int qd = r[4] << 8 | r[5]; qd > 0; qd--)	/* skip the question */
    {
      while (o < m && r[o] && !(r[o] & 0xc0))
	o += r[o] + 1;
      o += (o < m && (r[o] & 0xc0)) ? 2 : 1;
      o += 4;
    }
  for (; an > 0 && o < m; an--)
    {
      while (o < m && r[o] && !(r[o] & 0xc0))
	o += r[o] + 1;
      o += (o < m && (r[o] & 0xc0)) ? 2 : 1;
      if (o + 10 > m)
	return 0;
      int type = r[o] << 8 | r[o + 1], len = r[o + 8] << 8 | r[o + 9];
      o += 10;
      if (type == 1 && len == 4 && o + 4 <= m)
	{
	  unsigned ip;
	  memcpy (&ip, r + o, 4);
	  return ip;
	}
      o += len;
    }
  return 0;
}

/* The battery, for RISC OS's icon bar (!Battery on HardDisc4): every 10
   seconds what Linux says of the machine's battery (the first supply of
   type Battery in /sys/class/power_supply that is the system's own and
   present) is written to /riscos/battery/status as name=value lines:
     percent=   how full, 0 to 100
     state=     charging, discharging, full, or idle (on the mains, not
                charging)
     minutes=   to empty when discharging, to full when charging; -1 when
                Linux doesn't say and it can't be worked out
     mains=     1 with a mains or USB supply connected, 0 without, -1 when
                Linux has none to ask
     name=      Linux's name for the battery
   With no battery there is no file (and no icon). BATTERY_DIR is for
   testing. */
#ifndef BATTERY_DIR
#define BATTERY_DIR "/sys/class/power_supply"
#endif
#ifndef BATTERY_STATUS
#define BATTERY_STATUS "/riscos/battery/status"
#endif

/* a file of a supply as text (without its newline); 0, or -1 if absent */
static int
battery_text (const char *supply, const char *file, char *out, size_t size)
{
  char path[300];
  snprintf (path, sizeof path, BATTERY_DIR "/%s/%s", supply, file);
  int fd = open (path, O_RDONLY | O_CLOEXEC);
  if (fd < 0)
    return -1;
  ssize_t n = read (fd, out, size - 1);
  close (fd);
  if (n <= 0)
    return -1;
  out[n] = 0;
  out[strcspn (out, "\n")] = 0;
  return 0;
}

/* and as a number; 0, or -1 if absent or not one */
static int
battery_number (const char *supply, const char *file, long long *out)
{
  char text[64], *end;
  if (battery_text (supply, file, text, sizeof text))
    return -1;
  *out = strtoll (text, &end, 10);
  return end == text ? -1 : 0;
}

/* writes the status of the battery, or removes it; 1 with a battery */
static int
battery_scan (void)
{
  char name[128] = "", type[32], text[64];
  int mains = -1;
  DIR *d = opendir (BATTERY_DIR);
  struct dirent *e;
  while (d && (e = readdir (d)) != NULL)
    {
      long long v;
      if (e->d_name[0] == '.' || strlen (e->d_name) >= sizeof name
	  || battery_text (e->d_name, "type", type, sizeof type))
	continue;
      if (!strcmp (type, "Battery"))
	{
	  /* not a mouse's or a keyboard's, and one that is fitted; the
	     first by name, so that it's the same one each time */
	  if (!battery_text (e->d_name, "scope", text, sizeof text) && !strcmp (text, "Device"))
	    continue;
	  if (!battery_number (e->d_name, "present", &v) && v == 0)
	    continue;
	  if (!name[0] || strcmp (e->d_name, name) < 0)
	    strcpy (name, e->d_name);
	}
      else if (!battery_number (e->d_name, "online", &v))
	{
	  if (mains < 0)
	    mains = 0;
	  if (v)
	    mains = 1;
	}
    }
  if (d)
    closedir (d);
  if (!name[0])
    {
      unlink (BATTERY_STATUS);
      return 0;
    }

  /* how full: Linux's figure, or energy (or charge) now over full */
  long long percent = -1, now = -1, full = -1, rate = -1, t;
  int energy = !battery_number (name, "energy_now", &now);
  if (energy)
    battery_number (name, "energy_full", &full);
  else if (!battery_number (name, "charge_now", &now))
    battery_number (name, "charge_full", &full);
  if (battery_number (name, "capacity", &percent))
    percent = now >= 0 && full > 0 ? (now * 100 + full / 2) / full : -1;
  if (percent > 100)
    percent = 100;

  const char *state = "idle";
  if (battery_text (name, "status", text, sizeof text))
    text[0] = 0;
  if (!strcmp (text, "Charging"))
    state = "charging";
  else if (!strcmp (text, "Discharging"))
    state = "discharging";
  else if (!strcmp (text, "Full"))
    state = "full";
  else if (mains == 0)
    state = "discharging";	/* "Unknown" or "Not charging" and no mains */
  if (mains < 0 && strcmp (state, "discharging"))
    mains = 1;			/* nothing to ask, but it isn't running down */

  /* how long: Linux's figure (seconds; now, or the average, which is all
     the Argon ONE UP's driver gives), or what is left (or to come) over
     the rate it is going at */
  long long minutes = -1;
  int charging = !strcmp (state, "charging");
  if (charging || !strcmp (state, "discharging"))
    {
      if ((!battery_number (name, charging ? "time_to_full_now" : "time_to_empty_now", &t) && t > 0)
	  || (!battery_number (name, charging ? "time_to_full_avg" : "time_to_empty_avg", &t) && t > 0))
	minutes = (t + 30) / 60;
      else
	{
	  if (battery_number (name, energy ? "power_now" : "current_now", &rate))
	    rate = -1;
	  if (rate < 0)
	    rate = -rate;	/* some drivers give a discharge as negative */
	  long long left = charging ? full - now : now;
	  if (rate > 0 && now >= 0 && left >= 0 && (!charging || full > 0))
	    minutes = (left * 60 + rate / 2) / rate;
	}
      if (minutes > 99 * 60)
	minutes = -1;		/* a rate of next to nothing: not a time */
    }

  char out[400];
  int n = snprintf (out, sizeof out,
		    "percent=%lld\nstate=%s\nminutes=%lld\nmains=%d\nname=%s\n",
		    percent, state, minutes, mains, name);
  int fd = open (BATTERY_STATUS ".new", O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
  if (fd >= 0)
    {
      if (write (fd, out, n) != n) { }
      close (fd);
      rename (BATTERY_STATUS ".new", BATTERY_STATUS);
    }
  return 1;
}

/* The Argon ONE UP's driver turns the machine off itself when the battery
   falls under a figure of its own (5%), without a word to RISC OS.
   RISC OS's battery icon shuts RISC OS down properly at 5% (and without
   asking at 3%), so the driver's figure is set to 2: it then acts only if
   that didn't happen. */
static void
battery_backstop (void)
{
  int fd = open ("/sys/module/oneUpPower/parameters/soc_shutdown", O_RDWR | O_CLOEXEC);
  if (fd < 0)
    return;
  char v[16] = "";
  if (read (fd, v, sizeof v - 1) > 0 && atoi (v) != 2)
    {
      if (pwrite (fd, "2", 1, 0) != 1) { }
    }
  close (fd);
}

/* "About this computer" (Configure's System Info plug-in, *Type
   IXFS:$.riscos.about): what RISC OS can't see for itself, as name=value
   lines: model=, cpu= ("4 x Cortex-A72 at 1.80 GHz", or "2 x Cortex-A53
   at 1.42 GHz + 4 x Cortex-A72 at 1.80 GHz": each kind's top speed, from
   cpufreq, when Linux has it), arch= (the kernel's machine), kernel= (release and
   version), linux= (the distribution's PRETTY_NAME), memory= and free=
   (Linux's MemTotal and MemAvailable, MB), uptime= (seconds), display=
   (each connected DRM output: name and its first mode), sound= (each
   card's name). Rewritten every 10 seconds with the battery's state, so
   free= and uptime= stay current. (GitHub issue 3, from radrestoration.) */
#ifndef ABOUT_FILE
#define ABOUT_FILE "/riscos/about"
#endif
static int
about_read (const char *f, char *b, size_t n)
{
  int fd = open (f, O_RDONLY | O_CLOEXEC);
  ssize_t r = fd >= 0 ? read (fd, b, n - 1) : -1;
  if (fd >= 0)
    close (fd);
  b[r > 0 ? r : 0] = 0;
  return r > 0;
}

static const char *
about_core (unsigned imp, unsigned part)
{
  static const struct { unsigned short imp, part; const char *name; } t[] = {
    { 0x41, 0xd03, "Cortex-A53" }, { 0x41, 0xd04, "Cortex-A35" },
    { 0x41, 0xd05, "Cortex-A55" }, { 0x41, 0xd07, "Cortex-A57" },
    { 0x41, 0xd08, "Cortex-A72" }, { 0x41, 0xd09, "Cortex-A73" },
    { 0x41, 0xd0a, "Cortex-A75" }, { 0x41, 0xd0b, "Cortex-A76" },
    { 0x41, 0xd0c, "Neoverse-N1" }, { 0x41, 0xd0d, "Cortex-A77" },
    { 0x41, 0xd41, "Cortex-A78" }, { 0x41, 0xd44, "Cortex-X1" },
    { 0x41, 0xd46, "Cortex-A510" }, { 0x41, 0xd47, "Cortex-A710" },
    { 0x41, 0xd48, "Cortex-X2" }, { 0x41, 0xd4b, "Cortex-A78C" },
    { 0x41, 0xd4c, "Cortex-X1C" }, { 0x41, 0xd4d, "Cortex-A715" },
    { 0x41, 0xd4e, "Cortex-X3" }, { 0x41, 0xd80, "Cortex-A520" },
    { 0x41, 0xd81, "Cortex-A720" }, { 0x41, 0xd82, "Cortex-X4" },
    { 0x41, 0xd85, "Cortex-X925" }, { 0x41, 0xd87, "Cortex-A725" },
    { 0x41, 0xd0e, "Cortex-A76AE" }, { 0x41, 0xd40, "Neoverse-V1" },
    { 0x51, 0x001, "Oryon" }, { 0x51, 0x805, "Kryo 4xx Silver" },
    { 0x51, 0x804, "Kryo 4xx Gold" }, { 0x61, 0x000, "Apple" },
  };
  for (size_t i = 0; i < sizeof t / sizeof t[0]; i++)
    if (t[i].imp == imp && (t[i].part == part || imp == 0x61))
      return t[i].name;
  return NULL;
}

/* the processor: each core's MIDR (arm64 sysfs), counted by kind in the
   order first seen; or /proc/cpuinfo's "model name" (a PC) */
static void
about_cpu (char *o, size_t n)
{
  char names[8][40];
  int count[8], kinds = 0, cores = 0;
  long khz[8];			/* each kind's top speed (cpufreq), 0 unknown */
  for (int c = 0; c < 512; c++)
    {
      char f[96], b[32];
      snprintf (f, sizeof f, "/sys/devices/system/cpu/cpu%d/regs/identification/midr_el1", c);
      if (!about_read (f, b, sizeof b))
	{
	  snprintf (f, sizeof f, "/sys/devices/system/cpu/cpu%d", c);
	  if (access (f, F_OK) != 0)
	    break;
	  cores++;
	  continue;
	}
      unsigned long long m = strtoull (b, NULL, 16);
      unsigned imp = (m >> 24) & 0xff, part = (m >> 4) & 0xfff;
      char nm[40];
      const char *k = about_core (imp, part);
      if (k)
	snprintf (nm, sizeof nm, "%s", k);
      else
	snprintf (nm, sizeof nm, "core &%02X/&%03X", imp, part);
      int i;
      for (i = 0; i < kinds && strcmp (names[i], nm); i++)
	;
      if (i == kinds && kinds < 8)
	{
	  snprintf (names[kinds], sizeof names[0], "%s", nm);
	  khz[kinds] = 0;
	  count[kinds++] = 0;
	}
      if (i < kinds)
	{
	  count[i]++;
	  snprintf (f, sizeof f, "/sys/devices/system/cpu/cpu%d/cpufreq/cpuinfo_max_freq", c);
	  if (about_read (f, b, sizeof b) && atol (b) > khz[i])
	    khz[i] = atol (b);
	}
    }
  o[0] = 0;
  if (kinds)
    {
      for (int i = 0; i < kinds; i++)
	{
	  snprintf (o + strlen (o), n - strlen (o), "%s%d x %s", i ? " + " : "", count[i], names[i]);
	  if (khz[i] > 0)
	    snprintf (o + strlen (o), n - strlen (o), " at %ld.%02ld GHz",
		      (khz[i] + 5000) / 1000000, (khz[i] + 5000) / 10000 % 100);
	}
      return;
    }
  char ci[8192], *p;
  if (about_read ("/proc/cpuinfo", ci, sizeof ci) && (p = strstr (ci, "model name")) && (p = strchr (p, ':')))
    {
      p += 1 + strspn (p + 1, " \t");
      snprintf (o, n, "%d x %.*s", cores ? cores : 1, (int) strcspn (p, "\n"), p);
      char b[32], *q;
      long k = about_read ("/sys/devices/system/cpu/cpu0/cpufreq/cpuinfo_max_freq", b, sizeof b) ? atol (b) : 0;
      if (k <= 0 && (q = strstr (ci, "cpu MHz")) && (q = strchr (q, ':')))
	k = (long) (atof (q + 1) * 1000);
      if (k > 0 && !strstr (o, "Hz"))	/* (Intel's names have it) */
	snprintf (o + strlen (o), n - strlen (o), " at %ld.%02ld GHz",
		  (k + 5000) / 1000000, (k + 5000) / 10000 % 100);
    }
  else if (cores)
    snprintf (o, n, "%d cores", cores);
}

static long long
about_meminfo (const char *mi, const char *key)
{
  const char *p = strstr (mi, key);
  return p ? strtoll (p + strlen (key), NULL, 10) / 1024 : -1;
}

static void
about_write (void)
{
  char cpu[256], b[4096], tmp[] = ABOUT_FILE ".new";
  FILE *f = fopen (tmp, "w");
  if (!f)
    return;
  about_cpu (cpu, sizeof cpu);
  struct utsname u;
  if (uname (&u))
    memset (&u, 0, sizeof u);
  fprintf (f, "model=%s\ncpu=%s\narch=%s\nkernel=%s %s\n", model, cpu,
	   u.machine, u.release, u.version);
  /* the distribution: PRETTY_NAME="..." */
  char *p;
  if ((about_read ("/etc/os-release", b, sizeof b) || about_read ("/usr/lib/os-release", b, sizeof b))
      && (p = strstr (b, "PRETTY_NAME=")))
    {
      p += 12;
      if (*p == '"')
	p++;
      fprintf (f, "linux=%.*s\n", (int) strcspn (p, "\"\n"), p);
    }
  if (about_read ("/proc/meminfo", b, sizeof b))
    fprintf (f, "memory=%lld\nfree=%lld\n", about_meminfo (b, "MemTotal:"),
	     about_meminfo (b, "MemAvailable:"));
  if (about_read ("/proc/uptime", b, sizeof b))
    fprintf (f, "uptime=%lld\n", strtoll (b, NULL, 10));
  /* each connected output: "HDMI-A-1 1920x1080" */
  DIR *d = opendir ("/sys/class/drm");
  struct dirent *e;
  while (d && (e = readdir (d)) != NULL)
    {
      char fn[300], mode[64];
      if (strncmp (e->d_name, "card", 4) || !strchr (e->d_name, '-'))
	continue;
      snprintf (fn, sizeof fn, "/sys/class/drm/%s/status", e->d_name);
      if (!about_read (fn, b, 32) || strncmp (b, "connected", 9))
	continue;
      snprintf (fn, sizeof fn, "/sys/class/drm/%s/modes", e->d_name);
      if (!about_read (fn, mode, sizeof mode))
	mode[0] = 0;
      mode[strcspn (mode, "\n")] = 0;
      fprintf (f, "display=%s%s%s\n", strchr (e->d_name, '-') + 1, mode[0] ? " " : "", mode);
    }
  if (d)
    closedir (d);
  /* " 0 [vc4hdmi0       ]: vc4-hdmi - vc4-hdmi-0": the part after " - " */
  if (about_read ("/proc/asound/cards", b, sizeof b))
    for (char *l = b; *l; )
      {
	char *nl = strchr (l, '\n');
	size_t len = nl ? (size_t) (nl - l) : strlen (l);
	char *dash = strstr (l, " - ");
	if (l[0] == ' ' || (l[0] >= '0' && l[0] <= '9'))
	  if (dash && dash < l + len && isdigit ((unsigned char) l[strspn (l, " ")]))
	    fprintf (f, "sound=%.*s\n", (int) (l + len - dash - 3), dash + 3);
	if (!nl)
	  break;
	l = nl + 1;
      }
  if (fclose (f) == 0)
    rename (tmp, ABOUT_FILE);
  else
    unlink (tmp);
}

static void
battery_daemon (void)
{
  if (fork () != 0)
    return;
  int had = -1;
  for (;;)
    {
      battery_backstop ();
      about_write ();
      int have = battery_scan ();
      if (have != had && (have || had > 0))
	say (have ? "A battery: its state is in /riscos/battery/status%s"
	     : "The battery has gone%s", "");
      had = have;
      sleep (10);
    }
}

/* The time kept across starts, for a machine without a clock battery (a
   Pi): saved to /riscos/time whenever it's set from the network and as
   RISC OS ends, and put back at the start if the clock is behind it, so
   that the clock never starts in 1970. */
static void
save_time (void)
{
  char b[32];
  int n = snprintf (b, sizeof b, "%lld\n", (long long) time (NULL));
  int fd = open ("/riscos/time.new", O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
  if (fd < 0)
    return;
  if (write (fd, b, n) == n)
    {
      fsync (fd);
      close (fd);
      rename ("/riscos/time.new", "/riscos/time");
    }
  else
    close (fd);
}

static void
restore_time (void)
{
  char b[32];
  int fd = open ("/riscos/time", O_RDONLY | O_CLOEXEC);
  ssize_t n = fd >= 0 ? read (fd, b, sizeof b - 1) : -1;
  if (fd >= 0)
    close (fd);
  if (n <= 0)
    return;
  b[n] = 0;
  long long t = strtoll (b, NULL, 10);
  if (t > 1735689600LL && time (NULL) < t)
    {
      struct timeval tv = { (time_t) t, 0 };
      settimeofday (&tv, NULL);
    }
}

/* NTP (SNTP), all the time: once the network has an address and a name
   server (Ethernet or Wi-Fi may come up long after RISC OS starts), the
   time is set from pool.ntp.org, then again every hour. RISC OS reads
   Linux's clock directly, so its clock follows. */
static void
time_daemon (void)
{
  if (fork () != 0)
    return;
  for (;;)
    {
      char buf[2048] = "", state[32] = "", dns[100] = "", addr[32] = "";
      int fd = open ("/riscos/net/status", O_RDONLY | O_CLOEXEC);
      ssize_t n = fd >= 0 ? read (fd, buf, sizeof buf - 1) : -1;
      if (fd >= 0)
	close (fd);
      buf[n > 0 ? n : 0] = 0;
      for (char *l = strtok (buf, "\n"); l; l = strtok (NULL, "\n"))
	{
	  if (!strncmp (l, "state=", 6)) snprintf (state, sizeof state, "%s", l + 6);
	  if (!strncmp (l, "dns=", 4)) snprintf (dns, sizeof dns, "%s", l + 4);
	  if (!strncmp (l, "address=", 8)) snprintf (addr, sizeof addr, "%s", l + 8);
	}
      if (dns[0] && addr[0] && net_time (dns, 1) == 0)
	sleep (3600);
      else
	sleep (10);
    }
}

static int
net_time (const char *dns, int quiet)
{
  char first[32];
  int i = 0;
  while (dns[i] && dns[i] != ' ' && i < 31)
    {
      first[i] = dns[i];
      i++;
    }
  first[i] = 0;
  struct in_addr srv;
  if (!inet_aton (first, &srv))
    return -1;
  for (int tries = 0; tries < 2; tries++)
    {
      unsigned ip = dns_a (srv.s_addr, "pool.ntp.org");
      if (!ip)
	continue;
      unsigned char q[48] = { 0x23 }, r[48];	/* v4, client */
      if (udp_ask (ip, 123, q, 48, r, 48) < 48 || (r[0] & 7) != 4)
	continue;
      unsigned secs = (unsigned) r[40] << 24 | r[41] << 16 | r[42] << 8 | r[43];
      unsigned frac = (unsigned) r[44] << 24 | r[45] << 16 | r[46] << 8 | r[47];
      long long ut = (long long) secs - 2208988800LL;
      if (ut < 1735689600LL)			/* before 2025: not believed */
	continue;
      struct timeval tv = { (time_t) ut, (long) (((unsigned long long) frac * 1000000) >> 32) };
      if (settimeofday (&tv, NULL) == 0)
	{
	  if (!quiet)
	    say ("Time: set from the network\n", "");
	  save_time ();
	  return 0;
	}
    }
  if (!quiet)
    say ("Time: not set from the network (no answer)\n", "");
  return -1;
}

/* --- sound: rol-snd plays what RISC OS's LinuxAudio module sends to
   /run/riscos-sound (its messages: /riscos/sound/log.txt) */
static void
sound_up (void)
{
  mkdir ("/riscos/sound", 0755);
  pid_t p = fork ();
  if (p == 0)
    {
      int null = open ("/dev/null", O_RDWR);
      int log = open ("/riscos/sound/log.txt", O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW, 0644);
      dup2 (null, 0);
      dup2 (log >= 0 ? log : null, 1);
      dup2 (log >= 0 ? log : null, 2);
      setsid ();
      execl ("/opt/riscos/rol-snd", "rol-snd", (char *) NULL);
      _exit (127);
    }
  /* RISC OS reads the list of cards that play (/riscos/sound/cards) and
     the rates of the one in use (/riscos/sound/rates) as it starts, and
     rol-snd writes them a moment after it does (the first scan, even when
     there is no card). Starting RISC OS before that left it with those of
     an earlier start, or none, until the next start: wait (3 seconds at
     most) for them to be written afresh (the rates only if there's a card). */
  if (p > 0)
    {
      static const char *const f[2] = { "/riscos/sound/cards", "/riscos/sound/rates" };
      struct stat before[2], now;
      int had[2], fresh[2] = { 0, 0 }, extra = 0;
      for (int k = 0; k < 2; k++)
	had[k] = stat (f[k], &before[k]) == 0;
      for (int i = 0; i < 30; i++)
	{
	  usleep (100000);
	  for (int k = 0; k < 2; k++)
	    if (!fresh[k] && stat (f[k], &now) == 0
		&& (!had[k] || now.st_ino != before[k].st_ino
		    || now.st_mtim.tv_sec != before[k].st_mtim.tv_sec
		    || now.st_mtim.tv_nsec != before[k].st_mtim.tv_nsec))
	      fresh[k] = 1;
	  /* no card (an empty list): rol-snd writes no rates */
	  if (fresh[0] && stat (f[0], &now) == 0 && now.st_size == 0)
	    break;
	  if (fresh[0] && fresh[1])
	    break;
	  /* (rol-snd leaves rates that haven't changed alone: a second
	     after the list, those that were there are the ones) */
	  if (fresh[0] && had[1] && ++extra >= 10)
	    break;
	}
    }
}

/* Test bed job mode (development): a second disk (/dev/vdb, ext4) with
   "boot" (an Obey file RISC OS runs as its boot sequence), "mode" (native
   or qemu) and "timeout" (seconds). RISC OS runs without a screen, its
   console goes to "console" on that disk, and the machine powers off. */
static void
job_mode (void)
{
  mkdir ("/job", 0755);
  if (mount ("/dev/vdb", "/job", "ext4", 0, NULL))
    return;
  char m[32] = "native", t[16] = "600";
  int fd = open ("/job/mode", O_RDONLY | O_CLOEXEC);
  if (fd >= 0)
    {
      ssize_t n = read (fd, m, sizeof m - 1);
      m[n > 0 ? n : 0] = 0;
      m[strcspn (m, "\r\n")] = 0;
      close (fd);
    }
  fd = open ("/job/timeout", O_RDONLY | O_CLOEXEC);
  if (fd >= 0)
    {
      ssize_t n = read (fd, t, sizeof t - 1);
      t[n > 0 ? n : 0] = 0;
      close (fd);
    }
  int native = !strcmp (m, "native");
  fd = open ("/proc/sys/vm/mmap_min_addr", O_WRONLY | O_CLOEXEC);
  if (fd >= 0)
    {
      if (write (fd, "4096", 4) < 0) { }
      close (fd);
    }
  setenv ("RISC_OS_Alias_IXFSBoot", "Obey IXFS:$.job.boot", 1);
  pid_t pid = fork ();
  if (pid == 0)
    {
      int null = open ("/dev/null", O_RDWR);
      int out = open ("/job/console", O_WRONLY | O_CREAT | O_TRUNC, 0644);
      dup2 (null, 0);
      dup2 (out, 1);
      dup2 (out, 2);
      setsid ();
      if (chdir ("/job")) { }
      if (native)
	execl ("/opt/riscos/RISCOS.IMG", "RISCOS.IMG", "--abort-on-input",
	       (char *) NULL);
      else
	execl ("/opt/riscos/qemu-arm-riscos", "qemu-arm-riscos",
	       "/opt/riscos/RISCOS.IMG", "--abort-on-input", (char *) NULL);
      _exit (127);
    }
  int limit = atoi (t), st = 0, done = 0;
  for (int i = 0; i < limit * 10 && !done; i++)
    {
      if (waitpid (pid, &st, WNOHANG) == pid)
	done = 1;
      else
	usleep (100000);
    }
  if (!done)
    {
      kill (-pid, SIGKILL);
      kill (pid, SIGKILL);
      waitpid (pid, &st, 0);
    }
  char r[64];
  snprintf (r, sizeof r, "%s %d\n", done ? "status" : "timeout",
	    WIFEXITED (st) ? WEXITSTATUS (st) : 128 + WTERMSIG (st));
  fd = open ("/job/result", O_WRONLY | O_CREAT | O_TRUNC, 0644);
  if (fd >= 0)
    {
      if (write (fd, r, strlen (r)) < 0) { }
      close (fd);
    }
  sync ();
  umount ("/job");
  sync ();
  machine_off (RB_POWER_OFF);
}

/* Testing (riscos-linux-testbed's tools/native-vm): with a 9p share
   "host" (the host's whole file system), run one program from the host in
   a chroot there, natively, and power off: /tmp/rol-native-vm/job holds
   its argv and env (NUL-separated) and cwd; stdout, stderr, status and the
   kernel's messages (dmesg) come back there. Without the share (any real
   machine), nothing happens here. */
static int
read_file (const char *path, char *buf, size_t size)
{
  int fd = open (path, O_RDONLY | O_CLOEXEC);
  if (fd < 0)
    return -1;
  ssize_t n = read (fd, buf, size - 1);
  close (fd);
  if (n < 0)
    return -1;
  buf[n] = 0;
  return n;
}

static void
host_job (void)
{
  {
    int t = open (console_dev, O_WRONLY | O_NOCTTY | O_CLOEXEC);
    if (t >= 0 && write (t, "host_job\n", 9) < 0) { }
    if (t >= 0) close (t);
  }
  mkdir ("/host", 0755);
  if (mount ("host", "/host", "9p", 0, "trans=virtio,version=9p2000.L,msize=524288,cache=none"))
    {
      if (errno != ENOENT)
	{
	  int t = open (console_dev, O_WRONLY | O_NOCTTY | O_CLOEXEC);
	  char m[128];
	  snprintf (m, sizeof m, "host_job: mount: %s\n", strerror (errno));
	  if (t >= 0 && write (t, m, strlen (m)) < 0) { }
	}
      return;
    }
  const char *J = "/host/tmp/rol-native-vm/job/";
  static char av[65536], ev[65536], cwd[4096], path[4200];
  snprintf (path, sizeof path, "%sargv", J);
  int an = read_file (path, av, sizeof av);
  snprintf (path, sizeof path, "%senv", J);
  int en = read_file (path, ev, sizeof ev);
  snprintf (path, sizeof path, "%scwd", J);
  read_file (path, cwd, sizeof cwd);
  cwd[strcspn (cwd, "\n")] = 0;
  int fd = open ("/proc/sys/vm/mmap_min_addr", O_WRONLY | O_CLOEXEC);
  if (fd >= 0)
    {
      if (write (fd, "4096", 4) < 0) { }
      close (fd);
    }
  /* the kernel's reports of fatal signals, for J/dmesg */
  {
    const char *f[] = { "/proc/sys/kernel/print-fatal-signals",
			"/proc/sys/debug/exception-trace" };
    for (int i = 0; i < 2; i++)
      {
	int k = open (f[i], O_WRONLY | O_CLOEXEC);
	if (k >= 0)
	  {
	    if (write (k, "1", 1) < 0) { }
	    close (k);
	  }
      }
  }
  mount ("proc", "/host/proc", "proc", 0, NULL);
  mount ("/dev", "/host/dev", NULL, MS_BIND | MS_REC, NULL);
  char *argv[256], *envp[512];
  int na = 0, ne = 0;
  for (int i = 0; i < an && na < 255; i += strlen (av + i) + 1)
    argv[na++] = av + i;
  argv[na] = NULL;
  for (int i = 0; en > 0 && i < en && ne < 511; i += strlen (ev + i) + 1)
    envp[ne++] = ev + i;
  envp[ne] = NULL;
  int st = 127 << 8;
  if (na > 0)
    {
      pid_t pid = fork ();
      if (pid == 0)
	{
	  int in = open ("/dev/null", O_RDONLY);
	  snprintf (path, sizeof path, "%sstdout", J);
	  int out = open (path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
	  snprintf (path, sizeof path, "%sstderr", J);
	  int err = open (path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
	  dup2 (in, 0);
	  dup2 (out, 1);
	  dup2 (err, 2);
	  setsid ();
	  if (chroot ("/host") || chdir (cwd[0] ? cwd : "/"))
	    _exit (126);
	  execve (argv[0], argv, envp);
	  _exit (127);
	}
      waitpid (pid, &st, 0);
    }
  {
    snprintf (path, sizeof path, "%sdmesg", J);
    int out = open (path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    int km = open ("/dev/kmsg", O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    static char kb[8192];
    ssize_t n;
    while (km >= 0 && out >= 0 && (n = read (km, kb, sizeof kb)) > 0)
      if (write (out, kb, n) < 0) { }
    if (km >= 0) close (km);
    if (out >= 0) close (out);
  }
  char r[32];
  snprintf (r, sizeof r, "%d\n",
	    WIFEXITED (st) ? WEXITSTATUS (st) : 128 + WTERMSIG (st));
  snprintf (path, sizeof path, "%sstatus", J);
  fd = open (path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
  if (fd >= 0)
    {
      if (write (fd, r, strlen (r)) < 0) { }
      close (fd);
    }
  sync ();
  machine_off (RB_POWER_OFF);
}

/* Windows Dev Kit 2023 (Qualcomm SC8280XP): the audio and compute DSPs' and
   the GPU's firmware are Microsoft's, signed for this machine, so not on
   this image: the first time, they're copied from Windows's driver store
   (the NVMe's Windows partition, read-only) to /lib/firmware, where Linux's
   device tree names them; then the DSPs are started (they failed to at
   boot, with no firmware). The display and the USB-A ports work without. */
#define WDK_FW "/lib/firmware/qcom/sc8280xp/microsoft/blackrock"
static const char *const wdk_fw[] = { "qcadsp8280.mbn", "qccdsp8280.mbn",
				      "qcdxkmsuc8280.mbn" };

static int
copy_file (const char *from, const char *to)
{
  int in = open (from, O_RDONLY | O_CLOEXEC);
  if (in < 0)
    return -1;
  char tmp[600];
  snprintf (tmp, sizeof tmp, "%s.new", to);
  int out = open (tmp, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
  int ok = out >= 0;
  char buf[65536];
  ssize_t n;
  while (ok && (n = read (in, buf, sizeof buf)) > 0)
    ok = write (out, buf, n) == n;
  close (in);
  if (out >= 0)
    close (out);
  if (ok)
    ok = rename (tmp, to) == 0;
  else
    unlink (tmp);
  return ok ? 0 : -1;
}

static void
wdk_firmware (void)
{
  char p[512];
  int missing = 0;
  for (int i = 0; i < 3; i++)
    {
      snprintf (p, sizeof p, WDK_FW "/%s", wdk_fw[i]);
      missing += access (p, F_OK) != 0;
    }
  if (missing)
    {
      mkdir ("/lib", 0755);
      mkdir ("/lib/firmware", 0755);
      mkdir ("/lib/firmware/qcom", 0755);
      mkdir ("/lib/firmware/qcom/sc8280xp", 0755);
      mkdir ("/lib/firmware/qcom/sc8280xp/microsoft", 0755);
      mkdir (WDK_FW, 0755);
      mkdir ("/run/win", 0755);
      const char *disks[] = { "/dev/nvme0n1p", "/dev/sda", "/dev/sdb" };
      for (int d = 0; d < 3 && missing; d++)
	for (int n = 1; n <= 8 && missing; n++)
	  {
	    char dev[64];
	    snprintf (dev, sizeof dev, "%s%d", disks[d], n);
	    if (access (dev, F_OK)
		|| mount (dev, "/run/win", "ntfs3", MS_RDONLY, NULL))
	      continue;
	    DIR *dr = opendir ("/run/win/Windows/System32/DriverStore/FileRepository");
	    struct dirent *e;
	    while (dr && missing && (e = readdir (dr)))
	      for (int i = 0; i < 3; i++)
		{
		  char to[512];
		  snprintf (to, sizeof to, WDK_FW "/%s", wdk_fw[i]);
		  if (access (to, F_OK) == 0)
		    continue;
		  snprintf (p, sizeof p,
			    "/run/win/Windows/System32/DriverStore/FileRepository/%s/%s",
			    e->d_name, wdk_fw[i]);
		  if (copy_file (p, to) == 0)
		    {
		      say ("Firmware from Windows: %s\n", wdk_fw[i]);
		      missing--;
		    }
		}
	    if (dr)
	      closedir (dr);
	    umount ("/run/win");
	  }
      sync ();
      if (missing)
	say ("Windows's firmware for the DSPs and GPU wasn't found: "
	     "no sound or USB-C until it is (see README.txt).\n", "");
    }
  /* start the DSPs whose firmware is now there; but not when this system
     is on a disc in a USB-C port: the audio DSP takes those ports over
     as it starts (its USB-C and charging service), which resets them and
     takes the disc away. Then the USB-A ports and the mini DisplayPort
     still work; USB-C needs the disc in a USB-A port. */
  {
    struct stat rs;
    char link[96], path[512] = "";
    if (stat ("/", &rs) == 0)
      {
	snprintf (link, sizeof link, "/sys/dev/block/%u:%u",
		  major (rs.st_dev), minor (rs.st_dev));
	ssize_t n = readlink (link, path, sizeof path - 1);
	path[n > 0 ? n : 0] = 0;
      }
    if (strstr (path, "a600000.usb") || strstr (path, "a800000.usb"))
      {
	say ("This system is on a disc in a USB-C port: the DSPs (USB-C, "
	     "sound over USB-C) are left off, as starting them resets "
	     "those ports. Use a USB-A port for the disc to have them.\n", "");
	return;
      }
  }
  for (int r = 0; r < 8; r++)
    {
      char st[16] = "", fw[256] = "";
      snprintf (p, sizeof p, "/sys/class/remoteproc/remoteproc%d/state", r);
      int fd = open (p, O_RDONLY | O_CLOEXEC);
      if (fd < 0)
	continue;
      ssize_t k = read (fd, st, sizeof st - 1);
      close (fd);
      st[k > 0 ? k : 0] = 0;
      snprintf (p, sizeof p, "/sys/class/remoteproc/remoteproc%d/firmware", r);
      fd = open (p, O_RDONLY | O_CLOEXEC);
      k = fd >= 0 ? read (fd, fw, sizeof fw - 1) : -1;
      if (fd >= 0)
	close (fd);
      fw[k > 0 ? k : 0] = 0;
      fw[strcspn (fw, "\n")] = 0;
      char path[512];
      snprintf (path, sizeof path, "/lib/firmware/%s", fw);
      if (strncmp (st, "offline", 7) || !fw[0] || access (path, F_OK))
	continue;
      snprintf (p, sizeof p, "/sys/class/remoteproc/remoteproc%d/state", r);
      fd = open (p, O_WRONLY | O_CLOEXEC);
      if (fd >= 0)
	{
	  if (write (fd, "start", 5) < 0) { }
	  close (fd);
	}
    }
}

/* The kernel's messages, kept in /riscos/kernel-log.txt as they come (each
   written straight to the disc), so that if the machine stops later, or the
   screen goes off, they can be read on another computer. */
static void
kernel_log (void)
{
  pid_t k = fork ();
  if (k != 0)
    return;
  int in = open ("/dev/kmsg", O_RDONLY | O_CLOEXEC);
  int out = open ("/riscos/kernel-log.txt", O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW | O_CLOEXEC, 0644);
  if (in < 0 || out < 0)
    _exit (0);
  char buf[8192];
  for (;;)
    {
      ssize_t n = read (in, buf, sizeof buf);
      if (n < 0 && errno == EPIPE)
	continue;		/* messages were lost: carry on */
      if (n <= 0)
	break;
      /* "level,seq,time,flags;text": keep the time and the text */
      char *semi = memchr (buf, ';', n);
      char *c1 = memchr (buf, ',', n);
      char *c2 = c1 ? memchr (c1 + 1, ',', buf + n - c1 - 1) : NULL;
      char line[8300];
      int len;
      if (semi && c2 && c2 < semi)
	{
	  char *c3 = memchr (c2 + 1, ',', semi - c2 - 1);
	  long us = atol (c2 + 1);
	  char *nl = memchr (semi + 1, '\n', buf + n - semi - 1);
	  int tl = nl ? nl - semi - 1 : buf + n - semi - 1;
	  len = snprintf (line, sizeof line, "[%5ld.%06ld] %.*s\n",
			  us / 1000000, us % 1000000, tl, semi + 1);
	  (void) c3;
	}
      else
	len = snprintf (line, sizeof line, "%.*s", (int) n, buf);
      if (len > (int) sizeof line - 1)
	len = sizeof line - 1;
      if (write (out, line, len) < 0) { }
      fdatasync (out);
    }
  _exit (0);
}

/* --- protected RISC OS: unless /etc/riscos/protect says "off", RISC OS
   runs as the user "riscos" (uid 1000) in its own view of the files (rol-fb
   sets that up: ROL_CONFINE). The switch is in /etc, which RISC OS can only
   read, so RISC OS can't turn it off. This gives that user the devices
   RISC OS uses itself (group video: also a Pi 3 or 4's GPIO registers,
   /dev/gpiomem, for the ROM's GPIO HAL devices) and its own folders. */
#define RO_UID 1000
#define RO_GID 1000
#define VIDEO_GID 44
static int
protect_on (void)
{
  char b[8] = "";
  int fd = open ("/etc/riscos/protect", O_RDONLY | O_CLOEXEC);
  if (fd >= 0)
    {
      if (read (fd, b, sizeof b - 1) < 0) { }
      close (fd);
    }
  return strncmp (b, "off", 3) != 0;
}

static void
protect_setup (void)
{
  const char *own[] = { "/riscos", "/riscos/net", "/riscos/sound", "/riscos/cmd", "/riscos/battery", "/riscos/HardDisc4", NULL };
  for (int i = 0; own[i]; i++)
    {
      mkdir (own[i], 0755);
      if (lchown (own[i], RO_UID, RO_GID)) { }
    }
  /* Configure's Linux network writes /riscos/net/config (rol-netd made the
     first one, as root): RISC OS's, so that it can (status stays root's,
     for RISC OS to read) */
  if (lchown ("/riscos/net/config", RO_UID, RO_GID)) { }
  DIR *d = opendir ("/dev");
  struct dirent *e;
  while (d && (e = readdir (d)))
    if (!strncmp (e->d_name, "video", 5) || !strncmp (e->d_name, "media", 5)
	|| !strcmp (e->d_name, "vchiq") || !strcmp (e->d_name, "vcio")
	|| !strcmp (e->d_name, "gpiomem"))
      {
	char p[300];
	snprintf (p, sizeof p, "/dev/%s", e->d_name);
	if (lchown (p, 0, VIDEO_GID)) { }
	chmod (p, 0660);
      }
  if (d)
    closedir (d);
  /* the sound FIFO, there before RISC OS's view of /run is made */
  struct stat st;
  if (stat ("/run/riscos-sound", &st))
    mkfifo ("/run/riscos-sound", 0666);
  chmod ("/run/riscos-sound", 0666);
  char v[32];
  snprintf (v, sizeof v, "%d:%d:%d", RO_UID, RO_GID, VIDEO_GID);
  setenv ("ROL_CONFINE", v, 1);
}

/* !Boot.Loader: the FAT partition the machine starts from (the kernels, a
   Pi's firmware and config.txt, LOGS), as on a Pi running RISC OS itself,
   where !Boot.Loader is that partition. It is mounted over HardDisc4's
   !Boot/Loader directory, RISC OS's user's, before RISC OS starts (so
   RISC OS's own view of the files has it), and unmounted at the end with
   the other mounts of the partition (fat_umount_all).

   RISC OS's CMOS RAM is the file CMOS in that directory, so it is then
   the partition's, as on a Pi: the first time, HardDisc4's copy is put
   there. At the end the partition's copy is put back in HardDisc4's
   directory underneath, so that a start without the partition (it can't
   be mounted, or an older riscos-support) has the same settings. */
#define LOADER "/riscos/HardDisc4/!Boot/Loader"
static int loader_mounted;
static unsigned char loader_cmos[4096];
static ssize_t loader_cmos_len = -1;

static ssize_t
loader_read_cmos (void)
{
  int fd = open (LOADER "/CMOS", O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
  if (fd < 0)
    return -1;
  ssize_t n = read (fd, loader_cmos, sizeof loader_cmos);
  close (fd);
  return n > 0 && n < (ssize_t) sizeof loader_cmos ? n : -1;
}

static void
loader_write (const char *to, ssize_t n)
{
  int fd = open (LOADER "/CMOS.new", O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW | O_CLOEXEC, 0644);
  if (fd < 0)
    return;
  int ok = write (fd, loader_cmos, (size_t) n) == n;
  if (fchown (fd, RO_UID, RO_GID)) { }
  fsync (fd);
  close (fd);
  if (ok)
    rename (LOADER "/CMOS.new", to);
  else
    unlink (LOADER "/CMOS.new");
}

static void
loader_write_cmos (ssize_t n)
{
  loader_write (LOADER "/CMOS", n);
}

static void
loader_mount (void)
{
  struct stat st;
  char opt[128];
  if (!fat_dev[0] || lstat (LOADER, &st) || !S_ISDIR (st.st_mode))
    return;
  ssize_t have = loader_read_cmos ();
  snprintf (opt, sizeof opt, "uid=%d,gid=%d,fmask=0133,dmask=0022,shortname=mixed,flush", RO_UID, RO_GID);
  if (mount (fat_dev, LOADER, "vfat", MS_NOSUID | MS_NODEV | MS_NOATIME, opt))
    {
      say ("!Boot.Loader: the FAT partition couldn't be mounted (%s)\n", strerror (errno));
      return;
    }
  loader_mounted = 1;
  /* the first time: HardDisc4's settings go to the partition, and stay
     there as CMOS.bak too (the settings as they were before the move;
     riscos-support's updates keep CMOS.bak current after that) */
  if (have > 0 && access (LOADER "/CMOS", F_OK))
    {
      loader_write_cmos (have);
      if (access (LOADER "/CMOS.bak", F_OK))
	loader_write (LOADER "/CMOS.bak", have);
    }
}

/* at the end: the partition's CMOS, while it is still mounted... */
static void
loader_keep_cmos (void)
{
  loader_cmos_len = loader_mounted ? loader_read_cmos () : -1;
}

/* ...and into HardDisc4's own directory once it isn't */
static void
loader_put_cmos (void)
{
  struct statfs sf;
  if (loader_cmos_len <= 0 || statfs (LOADER, &sf) || sf.f_type == 0x4d44 /* FAT: still mounted */)
    return;
  loader_write_cmos (loader_cmos_len);
}

/* USB discs and cards appear in RISC OS as IXFS:$.riscos.media.NAME:
   rol-usbd mounts them there while RISC OS runs. /riscos/media is made a
   shared mount point, so that mounts made under it later reach RISC OS's
   own view of the files (rol-fb's confine() makes it a slave of this one).
   /riscos/mediactl is RISC OS's: it asks to eject a disc there, and
   rol-usbd lists the mounted ones in it ("discs"). */
static void
media_setup (void)
{
  mkdir ("/riscos/media", 0755);
  if (lchown ("/riscos/media", 0, 0)) { }
  chmod ("/riscos/media", 0755);
  /* mount points left by a machine switched off without unmounting */
  DIR *d = opendir ("/riscos/media");
  struct dirent *e;
  while (d && (e = readdir (d)))
    if (e->d_name[0] != '.')
      {
	char p[300];
	snprintf (p, sizeof p, "/riscos/media/%s", e->d_name);
	rmdir (p);
      }
  if (d)
    closedir (d);
  mount ("/riscos/media", "/riscos/media", NULL, MS_BIND, NULL);
  mount (NULL, "/riscos/media", NULL, MS_SHARED, NULL);
  mkdir ("/riscos/mediactl", 0755);
  if (lchown ("/riscos/mediactl", RO_UID, RO_GID)) { }
  unlink ("/riscos/mediactl/discs");
}

/* --- rol-cmd: runs Linux commands for RISC OS (*Linux, the updates
   application), when the image has it */
static void
cmd_up (void)
{
  if (access ("/opt/riscos/rol-cmd", X_OK) != 0)
    return;
  pid_t p = fork ();
  if (p == 0)
    {
      int null = open ("/dev/null", O_RDWR);
      dup2 (null, 0);
      dup2 (null, 1);
      dup2 (null, 2);
      setsid ();
      execl ("/opt/riscos/rol-cmd", "rol-cmd", (char *) NULL);
      _exit (127);
    }
  /* rol-usbd: gives RISC OS the USB devices Linux has no driver for */
  if (access ("/opt/riscos/rol-usbd", X_OK) == 0 && fork () == 0)
    {
      int null = open ("/dev/null", O_RDWR);
      dup2 (null, 0);
      dup2 (null, 1);
      dup2 (null, 2);
      setsid ();
      execl ("/opt/riscos/rol-usbd", "rol-usbd", (char *) NULL);
      _exit (127);
    }
  /* rol-discd: gives RISC OS the machine's internal discs that are in
     RISC OS's own format (it looks once, and stays only if there are any) */
  if (access ("/opt/riscos/rol-discd", X_OK) == 0 && fork () == 0)
    {
      int null = open ("/dev/null", O_RDWR);
      dup2 (null, 0);
      dup2 (null, 1);
      dup2 (null, 2);
      setsid ();
      execl ("/opt/riscos/rol-discd", "rol-discd", (char *) NULL);
      _exit (127);
    }
  /* rol-3d: draws for RISC OS programs on Linux's graphics driver (the
     Linux3D driver of RISC3D); it gives up root itself */
  if (access ("/opt/riscos/rol-3d", X_OK) == 0 && fork () == 0)
    {
      int null = open ("/dev/null", O_RDWR);
      dup2 (null, 0);
      dup2 (null, 1);
      dup2 (null, 2);
      setsid ();
      execl ("/opt/riscos/rol-3d", "rol-3d", (char *) NULL);
      _exit (127);
    }
  /* init-guard (riscos-support, from 1.0.0087-1): if systemd, sysvinit
     or udev got in, or /usr/sbin/init was replaced and put back, they're
     removed now and riscos-support installed again (apt, so after the
     network is up); nothing to do otherwise */
  {
    const char *g = access ("/var/lib/riscos/init-guard", X_OK) == 0 ? "/var/lib/riscos/init-guard"
      : access ("/usr/lib/riscos/init-guard", X_OK) == 0 ? "/usr/lib/riscos/init-guard" : NULL;
    if (g && fork () == 0)
      {
	int null = open ("/dev/null", O_RDWR);
	dup2 (null, 0);
	dup2 (null, 1);
	dup2 (null, 2);
	setsid ();
	execl (g, "init-guard", "repair", (char *) NULL);
	_exit (127);
      }
  }
  /* rol-print: printing through Linux's CUPS (riscos-print, from
     riscos-support 1.0.0086-1); it starts dbus, avahi, cupsd and ipp-usb */
  if (access ("/opt/riscos/rol-print", X_OK) == 0 && fork () == 0)
    {
      int null = open ("/dev/null", O_RDWR);
      dup2 (null, 0);
      dup2 (null, 1);
      dup2 (null, 2);
      setsid ();
      execl ("/opt/riscos/rol-print", "rol-print", (char *) NULL);
      _exit (127);
    }
}

/* The FAT partition checked, and repaired if it needs it, before anything
   mounts it (from riscos-support 1.0.0080-1). A machine switched off or
   reset without shutting down leaves it marked "not properly unmounted",
   and sometimes with a broken FAT; Linux then makes it read-only the
   first time a write meets the damage, and updates can't write the
   kernel or the Pi's firmware (George's Pi 4, 19 Nov 2026). Linux leaves
   it marked after an error too, so the next start-up checks it.
   dosfstools' fsck.fat -a -w (riscos-support depends on it); without it
   nothing is done. Its report goes to /riscos/fat-check.txt (and LOGS)
   and a line to the kernel's log; it's given 60 seconds. */
static void
fat_check (const char *dev)
{
  const char *fsck = NULL;
  if (access ("/usr/sbin/fsck.fat", X_OK) == 0)
    fsck = "/usr/sbin/fsck.fat";
  else if (access ("/sbin/fsck.fat", X_OK) == 0)
    fsck = "/sbin/fsck.fat";
  if (!fsck)
    return;
  pid_t pid = fork ();
  if (pid < 0)
    return;
  if (pid == 0)
    {
      int in = open ("/dev/null", O_RDONLY);
      int out = open ("/riscos/fat-check.txt", O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW, 0644);
      if (in >= 0)
	dup2 (in, 0);
      if (out >= 0)
	{
	  dup2 (out, 1);
	  dup2 (out, 2);
	}
      alarm (300);
      execl (fsck, "fsck.fat", "-a", "-w", dev, (char *) NULL);
      _exit (127);
    }
  int st = 0;
  while (waitpid (pid, &st, 0) < 0 && errno == EINTR)
    ;
  int r = WIFEXITED (st) ? WEXITSTATUS (st) : 128 + WTERMSIG (st);
  char m[200];
  /* fsck.fat: 0 nothing wrong, 1 errors found and corrected, else not */
  snprintf (m, sizeof m, "<5>rol-init: %s: FAT checked: %s\n", dev,
	    r == 0 ? "no errors" : r == 1 ? "errors found and repaired"
	    : "errors not repaired (see fat-check.txt)");
  int k = open ("/dev/kmsg", O_WRONLY | O_CLOEXEC);
  if (k >= 0)
    {
      if (write (k, m, strlen (m)) < 0) { }
      close (k);
    }
  if (r == 1)
    say ("The boot partition was checked and repaired (the machine wasn't shut down properly last time).\n", "");
  else if (r != 0)
    say ("The boot partition has errors that couldn't be repaired: see LOGS/fat-check.txt\n", "");
}

/* A forgotten root password: a file RESETPW (or RESETPW.TXT) on the card's
   FAT partition (the root file system's disk, partition 1) clears it, so
   the next *Linux or !Updates asks for a new one. ROLLBACK (or
   ROLLBACK.TXT) there puts back the RISC OS ROM the last update replaced.
   The file is removed. */
static void
reset_root_password (void)
{
  struct stat st;
  char sp[128], lk[512], disk[64] = "", dev[96] = "";
  if (stat ("/", &st))
    return;
  snprintf (sp, sizeof sp, "/sys/dev/block/%u:%u", major (st.st_dev), minor (st.st_dev));
  ssize_t n = readlink (sp, lk, sizeof lk - 1);
  if (n <= 0)
    return;
  lk[n] = 0;
  char *e = strrchr (lk, '/');
  if (!e)
    return;
  *e = 0;
  char *d = strrchr (lk, '/');
  snprintf (disk, sizeof disk, "%s", d ? d + 1 : lk);
  char bp[160];
  snprintf (bp, sizeof bp, "/sys/block/%s", disk);
  DIR *dir = opendir (bp);
  struct dirent *de;
  while (dir && (de = readdir (dir)))
    {
      char pp[400], b[16] = "";
      if (strncmp (de->d_name, disk, strlen (disk)))
	continue;
      snprintf (pp, sizeof pp, "%s/%s/partition", bp, de->d_name);
      int f = open (pp, O_RDONLY | O_CLOEXEC);
      if (f < 0)
	continue;
      if (read (f, b, sizeof b - 1) > 0 && atoi (b) == 1)
	snprintf (dev, sizeof dev, "/dev/%s", de->d_name);
      close (f);
    }
  if (dir)
    closedir (dir);
  if (!dev[0])
    return;
  snprintf (fat_dev, sizeof fat_dev, "%s", dev);
  fat_check (dev);
  mkdir ("/run/fat", 0700);
  if (mount (dev, "/run/fat", "vfat", MS_NOSUID | MS_NODEV | MS_NOEXEC, "shortname=mixed"))
    return;
  int found = 0, rollback = 0;
  if (unlink ("/run/fat/RESETPW") == 0)
    found = 1;
  if (unlink ("/run/fat/RESETPW.TXT") == 0)
    found = 1;
  if (unlink ("/run/fat/ROLLBACK") == 0)
    rollback = 1;
  if (unlink ("/run/fat/ROLLBACK.TXT") == 0)
    rollback = 1;
  sync ();
  nogrow = access ("/run/fat/NOGROW", F_OK) == 0 || access ("/run/fat/NOGROW.TXT", F_OK) == 0;
  umount ("/run/fat");
  rmdir ("/run/fat");
  /* ROLLBACK: the RISC OS ROM an update replaced (kept by riscos-rom's
     preinst in /opt/riscos/rollback) goes back in place; the one it
     replaces is kept as rollback/RISCOS.IMG.undone */
  if (rollback && access ("/opt/riscos/rollback/RISCOS.IMG", F_OK) == 0)
    {
      rename ("/opt/riscos/RISCOS.IMG", "/opt/riscos/rollback/RISCOS.IMG.undone");
      rename ("/opt/riscos/rollback/RISCOS.IMG", "/opt/riscos/RISCOS.IMG");
      sync ();
    }
  if (!found)
    return;
  /* root's hash -> "*" (no password: rol-cmd asks for a new one) */
  char buf[65536];
  int f = open ("/etc/shadow", O_RDONLY | O_CLOEXEC);
  if (f < 0)
    return;
  struct stat ss;
  fstat (f, &ss);
  n = read (f, buf, sizeof buf - 1);
  close (f);
  if (n <= 0)
    return;
  buf[n] = 0;
  char *r = !strncmp (buf, "root:", 5) ? buf : strstr (buf, "\nroot:");
  if (!r)
    return;
  if (*r == '\n')
    r++;
  char *h = r + 5, *c = strchr (h, ':');
  if (!c)
    return;
  f = open ("/etc/shadow.rol", O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0);
  if (f < 0)
    return;
  int ok = write (f, buf, (size_t) (h - buf)) == h - buf && write (f, "*", 1) == 1
	   && write (f, c, strlen (c)) == (ssize_t) strlen (c);
  if (fchown (f, ss.st_uid, ss.st_gid) || fchmod (f, ss.st_mode & 07777))
    ok = 0;
  fsync (f);
  close (f);
  if (ok)
    rename ("/etc/shadow.rol", "/etc/shadow");
  else
    unlink ("/etc/shadow.rol");
  memset (buf, 0, sizeof buf);
}

/* The logs on the FAT partition too (LOGS/riscos-log.txt and
   LOGS/kernel-log.txt), which any computer can read: when the screen
   stays dark, start, wait a minute or two, switch off and look there.
   Copied every 15 seconds for the first 3 minutes, and as RISC OS ends. */
static void
fat_logs_once (void)
{
  if (!fat_dev[0])
    return;
  /* Mounted for as short a time as possible, and never left mounted: no
     SIGTERM while it is (machine_off waits), no system-wide sync (that
     waited for every disc, up to 10 seconds: syncfs writes this one's
     data), and nothing mounted on top of a copy already there. */
  sigset_t term, old;
  sigemptyset (&term);
  sigaddset (&term, SIGTERM);
  sigprocmask (SIG_BLOCK, &term, &old);
  mkdir ("/run/fatlog", 0700);
  if (mount (fat_dev, "/run/fatlog", "vfat", MS_NOSUID | MS_NODEV | MS_NOEXEC, "shortname=mixed") == 0)
    {
      mkdir ("/run/fatlog/LOGS", 0755);
      copy_file ("/riscos/log.txt", "/run/fatlog/LOGS/riscos-log.txt");
      copy_file ("/riscos/kernel-log.txt", "/run/fatlog/LOGS/kernel-log.txt");
      copy_file ("/riscos/log.prev.txt", "/run/fatlog/LOGS/riscos-log.prev.txt");
      copy_file ("/riscos/kernel-log.prev.txt", "/run/fatlog/LOGS/kernel-log.prev.txt");
      copy_file ("/riscos/previous-end.txt", "/run/fatlog/LOGS/previous-end.txt");
      /* the network's: rol-netd's and wpa_supplicant's (Wi-Fi) */
      /* the FAT partition's check at start-up (fat_check) */
      copy_file ("/riscos/fat-check.txt", "/run/fatlog/LOGS/fat-check.txt");
      copy_file ("/riscos/net/log.txt", "/run/fatlog/LOGS/network-log.txt");
      copy_file ("/run/wpa_supplicant.log", "/run/fatlog/LOGS/wifi-log.txt");
      /* the sound's: rol-snd's (which card it chose, and why it couldn't
	 play), Linux's sound cards and their devices, and the card chosen
	 by hand, if one was (an earlier session's copy goes if there's
	 none now) */
      static const char *const snd[][2] = {
	{ "/riscos/sound/log.txt", "/run/fatlog/LOGS/sound-log.txt" },
	{ "/proc/asound/cards", "/run/fatlog/LOGS/sound-cards.txt" },
	{ "/proc/asound/pcm", "/run/fatlog/LOGS/sound-devices.txt" },
	{ "/riscos/sound/config", "/run/fatlog/LOGS/sound-config.txt" },
	/* (riscos-support 1.0.0103-1) the cards RISC OS is offered */
	{ "/riscos/sound/cards", "/run/fatlog/LOGS/sound-controllers.txt" },
      };
      for (unsigned k = 0; k < sizeof snd / sizeof *snd; k++)
	if (copy_file (snd[k][0], snd[k][1]))
	  unlink (snd[k][1]);
      /* written out now (riscos-support 1.0.0080-1): the partition is
	 also mounted at the Loader, so this umount isn't its last and
	 didn't write anything; the FAT stayed in memory for up to half a
	 minute, and switching off then broke the logs' cluster chains.
	 syncfs writes only this partition, without waiting for other discs */
      {
	int d = open ("/run/fatlog", O_RDONLY | O_DIRECTORY | O_CLOEXEC);
	if (d >= 0)
	  {
	    syncfs (d);
	    close (d);
	  }
      }
      if (umount ("/run/fatlog"))
	umount2 ("/run/fatlog", MNT_DETACH);
    }
  sigprocmask (SIG_SETMASK, &old, NULL);
}

/* Every mount of the FAT partition (and anything on /run/fat*), latest
   first, until none is left: really unmounted, not lazily */
static void
fat_umount_all (void)
{
  for (int pass = 0; pass < 8; pass++)
    {
      char mp[16][256];
      int n = 0;
      FILE *f = fopen ("/proc/mounts", "re");
      char line[1024];
      while (f && fgets (line, sizeof line, f) && n < 16)
	{
	  char dev[256], dir[256];
	  if (sscanf (line, "%255s %255s", dev, dir) == 2
	      && ((fat_dev[0] && !strcmp (dev, fat_dev)) || !strncmp (dir, "/run/fat", 8)))
	    snprintf (mp[n++], sizeof mp[0], "%s", dir);
	}
      if (f)
	fclose (f);
      if (!n)
	return;
      while (n > 0)
	if (umount (mp[--n]) && pass == 7)
	  umount2 (mp[n], MNT_DETACH);
      sync ();
    }
}

/* The copying child finishes the copy it may be in the middle of (it
   blocks SIGTERM while the partition is mounted), then ends */
static void
fat_logs_stop (void)
{
  if (fat_logs_pid <= 0)
    return;
  kill (fat_logs_pid, SIGTERM);
  for (int i = 0; i < 100 && waitpid (fat_logs_pid, NULL, WNOHANG) == 0; i++)
    usleep (50000);
  fat_logs_pid = 0;
}

static void
fat_logs (void)
{
  if (!fat_dev[0])
    return;
  fat_logs_pid = fork ();
  if (fat_logs_pid != 0)
    return;
  for (int i = 0; i < 12; i++)
    {
      sleep (15);
      fat_logs_once ();
    }
  _exit (0);
}

/* The root file system fills the disc: an image written to a bigger card
   or disc (or a VM's disc made bigger) has room after the last partition.
   At each start, if the root partition is the disc's last and at least
   64 MB follows it, the partition table (MBR, or GPT with its backup moved
   to the new end) is changed to end at the disc's end, the kernel told
   (BLKPG), and ext4 grown while mounted (EXT4_IOC_RESIZE_FS, as resize2fs
   does). A file NOGROW on the FAT partition (or /riscos/nogrow) stops it. */
#include <linux/blkpg.h>
#include <sys/statfs.h>
#define EXT4_IOC_RESIZE_FS _IOW('f', 16, unsigned long long)

static unsigned long long
sysfs_num (const char *path)
{
  char b[64];
  int fd = open (path, O_RDONLY | O_CLOEXEC);
  ssize_t n = fd >= 0 ? read (fd, b, sizeof b - 1) : -1;
  if (fd >= 0)
    close (fd);
  if (n <= 0)
    return 0;
  b[n] = 0;
  return strtoull (b, NULL, 10);
}

static uint32_t
crc32_gpt (const unsigned char *p, size_t n)
{
  uint32_t c = 0xFFFFFFFFu;
  while (n--)
    {
      c ^= *p++;
      for (int k = 0; k < 8; k++)
	c = (c >> 1) ^ (0xEDB88320u & -(c & 1));
    }
  return ~c;
}

static int
rw_at (int fd, void *buf, size_t n, unsigned long long off, int wr)
{
  ssize_t r = wr ? pwrite (fd, buf, n, off) : pread (fd, buf, n, off);
  return r == (ssize_t) n ? 0 : -1;
}

static uint64_t le64 (const unsigned char *p) { uint64_t v = 0; for (int i = 7; i >= 0; i--) v = v << 8 | p[i]; return v; }
static uint32_t le32 (const unsigned char *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t) p[3] << 24; }
static void put64 (unsigned char *p, uint64_t v) { for (int i = 0; i < 8; i++, v >>= 8) p[i] = v; }
static void put32 (unsigned char *p, uint32_t v) { for (int i = 0; i < 4; i++, v >>= 8) p[i] = v; }

static void
grow_root (void)
{
  if (nogrow || access ("/riscos/nogrow", F_OK) == 0)
    return;
  struct stat st;
  if (stat ("/", &st) != 0)
    return;
  char part[128], path[256], disk[64] = "";
  snprintf (part, sizeof part, "/sys/dev/block/%u:%u", major (st.st_dev), minor (st.st_dev));
  snprintf (path, sizeof path, "%s/partition", part);
  unsigned pno = sysfs_num (path);
  if (!pno)
    return;			/* not a partition */
  /* the disc: the partition's parent directory in sysfs */
  char real[PATH_MAX];
  if (!realpath (part, real))
    return;
  char *slash = strrchr (real, '/');
  if (!slash)
    return;
  *slash = 0;
  char *dn = strrchr (real, '/');
  if (!dn)
    return;
  snprintf (disk, sizeof disk, "%s", dn + 1);
  snprintf (path, sizeof path, "%s/start", part);
  unsigned long long start = sysfs_num (path);	/* 512-byte units */
  snprintf (path, sizeof path, "%s/size", part);
  unsigned long long size = sysfs_num (path);
  snprintf (path, sizeof path, "/sys/block/%s/size", disk);
  unsigned long long dsize = sysfs_num (path);
  snprintf (path, sizeof path, "/sys/block/%s/queue/logical_block_size", disk);
  unsigned lbs = sysfs_num (path);
  if (!start || !size || !dsize || (lbs != 512 && lbs != 4096))
    return;
  /* the last partition? (no other starts after this one) */
  DIR *d = opendir (real);
  if (!d)
    return;
  struct dirent *e;
  int last = 1;
  while ((e = readdir (d)))
    if (!strncmp (e->d_name, disk, strlen (disk)) && strcmp (e->d_name, disk))
      {
	snprintf (path, sizeof path, "%s/%s/start", real, e->d_name);
	if (sysfs_num (path) > start)
	  last = 0;
      }
  closedir (d);
  /* room after it: the GPT's backup takes 33 sectors (6 of 4096) */
  unsigned long long spl = lbs / 512;	/* 512-byte units per sector */
  unsigned long long dsec = dsize / spl;
  unsigned long long reserve = lbs == 512 ? 34 : 6;
  if (!last || dsize < start + size + 131072 + reserve * spl)
    return;
  snprintf (path, sizeof path, "/dev/%s", disk);
  int fd = open (path, O_RDWR | O_CLOEXEC);
  if (fd < 0)
    return;
  unsigned char s0[4096], hdr[4096];
  if (rw_at (fd, s0, lbs, 0, 0))
    goto out;
  if (s0[510] != 0x55 || s0[511] != 0xAA)
    goto out;
  unsigned long long pstart = start / spl, newsec;	/* in sectors */
  int gpt = 0;
  for (int i = 0; i < 4; i++)
    if (s0[446 + 16 * i + 4] == 0xEE)
      gpt = 1;
  if (!gpt)
    {
      if (pno > 4)
	goto out;		/* a logical partition: leave it */
      unsigned char *ent = s0 + 446 + 16 * (pno - 1);
      if (le32 (ent + 8) != pstart)
	goto out;
      unsigned long long end = dsec > 0xFFFFFFFFull ? 0xFFFFFFFFull : dsec;
      newsec = (end - pstart) & ~2047ull;	/* whole MiBs */
      if (newsec <= size / spl)
	goto out;
      put32 (ent + 12, newsec);
      if (rw_at (fd, s0, lbs, 0, 1))
	goto out;
    }
  else
    {
      if (rw_at (fd, hdr, lbs, lbs, 0) || memcmp (hdr, "EFI PART", 8))
	goto out;
      uint32_t hsz = le32 (hdr + 12);
      uint64_t elba = le64 (hdr + 72);
      uint32_t nent = le32 (hdr + 80), esz = le32 (hdr + 84);
      if (hsz < 92 || hsz > lbs || esz < 128 || nent > 1024 || (uint64_t) nent * esz > 1024 * 1024)
	goto out;
      size_t tb = (size_t) nent * esz;
      size_t tsec = (tb + lbs - 1) / lbs;
      unsigned char *tab = calloc (tsec, lbs);
      if (!tab || rw_at (fd, tab, tsec * lbs, elba * lbs, 0))
	{ free (tab); goto out; }
      unsigned char *ent = tab + (size_t) (pno - 1) * esz;
      if (pno > nent || le64 (ent + 32) != pstart)
	{ free (tab); goto out; }
      uint64_t lastusable = dsec - 1 - tsec - 1;
      uint64_t newend = ((lastusable + 1) & ~(2048ull / spl - 1)) - 1;	/* whole MiBs */
      if (newend <= le64 (ent + 40))
	{ free (tab); goto out; }
      put64 (ent + 40, newend);
      newsec = newend - pstart + 1;
      uint32_t tcrc = crc32_gpt (tab, tb);
      /* primary: header (alternate at the new end) and its table */
      put64 (hdr + 32, dsec - 1);
      put64 (hdr + 48, lastusable);
      put32 (hdr + 88, tcrc);
      put32 (hdr + 16, 0);
      put32 (hdr + 16, crc32_gpt (hdr, hsz));
      /* backup: the table just before the last sector, then its header */
      unsigned char bh[4096];
      memcpy (bh, hdr, lbs);
      put64 (bh + 24, dsec - 1);
      put64 (bh + 32, 1);
      put64 (bh + 72, dsec - 1 - tsec);
      put32 (bh + 16, 0);
      put32 (bh + 16, crc32_gpt (bh, hsz));
      int bad = rw_at (fd, tab, tsec * lbs, (elba) * lbs, 1)
	|| rw_at (fd, tab, tsec * lbs, (dsec - 1 - tsec) * lbs, 1)
	|| rw_at (fd, bh, lbs, (dsec - 1) * lbs, 1)
	|| rw_at (fd, hdr, lbs, lbs, 1);
      free (tab);
      if (bad)
	goto out;
      /* the protective MBR covers the whole disc */
      for (int i = 0; i < 4; i++)
	if (s0[446 + 16 * i + 4] == 0xEE)
	  put32 (s0 + 446 + 16 * i + 12, dsec - 1 > 0xFFFFFFFFull ? 0xFFFFFFFFu : (uint32_t) (dsec - 1));
      rw_at (fd, s0, lbs, 0, 1);
    }
  fsync (fd);
  /* the kernel's idea of the partition, while it's mounted */
  struct blkpg_partition bp = { 0 };
  bp.pno = pno;
  bp.start = (long long) pstart * lbs;
  bp.length = (long long) newsec * lbs;
  struct blkpg_ioctl_arg ba = { .op = BLKPG_RESIZE_PARTITION, .datalen = sizeof bp, .data = &bp };
  if (ioctl (fd, BLKPG, &ba) != 0)
    {
      say ("Root partition enlarged: the file system grows at the next start\n", "");
      goto out;
    }
  struct statfs sf;
  int rfd = open ("/", O_RDONLY | O_DIRECTORY | O_CLOEXEC);
  if (rfd >= 0 && fstatfs (rfd, &sf) == 0 && sf.f_bsize)
    {
      unsigned long long blocks = (unsigned long long) newsec * lbs / sf.f_bsize;
      char m[64];
      snprintf (m, sizeof m, "%llu MB", (unsigned long long) newsec * lbs >> 20);
      say ("Growing the file system to fill the disc (%s)...\n", m);
      char sm[96];
      snprintf (sm, sizeof sm, "Enlarging HardDisc4 to fill the disc (%s): first start only", m);
      splash (sm);
      if (ioctl (rfd, EXT4_IOC_RESIZE_FS, &blocks) == 0)
	say ("The file system now fills the disc (%s)\n", m);
      else
	say ("Couldn't grow the file system: %s\n", strerror (errno));
    }
  if (rfd >= 0)
    close (rfd);
out:
  close (fd);
}

/* RISC OS's RAM: what Linux has free for it (MemAvailable, less some for
   Linux itself to go on working: its screen, sound and network programs,
   files it caches, and QEMU's code buffer when RISC OS isn't native), up
   to 64GB, as ROL_RAMSIZE_MB for the HAL. *Fx 0 and the Task Manager
   show it; without it the kernel says 3GB whatever the machine has.
   From ROM 5.31-48 it may be over 4GB: each Wimp task's memory and each
   memory pool is a Linux memory file, so RISC OS can use it all, though
   one program still has only RISC OS's 4GB of addresses. An older ROM
   stops at 4095MB itself. */
static void
set_ram_size (int native)
{
  char buf[4096];
  int fd = open ("/proc/meminfo", O_RDONLY | O_CLOEXEC);
  ssize_t n = fd >= 0 ? read (fd, buf, sizeof buf - 1) : -1;
  if (fd >= 0)
    close (fd);
  if (n <= 0)
    return;
  buf[n] = 0;
  char *m = strstr (buf, "MemAvailable:");
  if (!m)
    return;
  long long kb = strtoll (m + 13, NULL, 10);
  /* the size in MB can be set: /riscos/ramsize (the number alone) */
  long long set = 0;
  {
    char rb[16];
    int rfd = open ("/riscos/ramsize", O_RDONLY | O_CLOEXEC);
    ssize_t rn = rfd >= 0 ? read (rfd, rb, sizeof rb - 1) : -1;
    if (rfd >= 0)
      close (rfd);
    if (rn > 0)
      {
	rb[rn] = 0;
	set = strtoll (rb, NULL, 10);
      }
  }
  long long mb = set > 0 ? set : kb / 1024 - (native ? 160 : 400);
  if (mb > 65536)
    mb = 65536;
  if (mb < 64)
    mb = 64;
  char v[16];
  snprintf (v, sizeof v, "%lld", mb);
  setenv ("ROL_RAMSIZE_MB", v, 1);
  say ("RISC OS's memory: %s MB\n", v);
}

/* The processor's caches, for OS_PlatformFeatures 33 (ROM 5.31-59 on):
   Linux's /sys/devices/system/cpu/cpu0/cache/index* as ROL_CACHEINFO for
   the HAL, which can't see /sys itself (RISC OS runs in its own root).
   One item per cache, comma-separated: <level><D|I|U>:<size>:<line>, the
   size and line length in bytes, e.g. "1D:32768:64,1I:49152:64,2U:1048576:64".
   An older ROM ignores it; without it the ROM gives level 1 as 32K split
   caches with 64-byte lines. */
static unsigned long
read_sys_number (const char *dir, const char *leaf)
{
  char p[128], b[32];
  snprintf (p, sizeof p, "%s/%s", dir, leaf);
  int fd = open (p, O_RDONLY | O_CLOEXEC);
  ssize_t n = fd >= 0 ? read (fd, b, sizeof b - 1) : -1;
  if (fd >= 0)
    close (fd);
  if (n <= 0)
    return 0;
  b[n] = 0;
  char *e;
  unsigned long v = strtoul (b, &e, 10);
  if (*e == 'K')
    v <<= 10;
  else if (*e == 'M')
    v <<= 20;
  return v;
}

static void
set_cache_info (void)
{
  char v[256] = "";
  size_t used = 0;
  for (int i = 0; i < 16; i++)
    {
      char dir[96], t[16] = "";
      snprintf (dir, sizeof dir, "/sys/devices/system/cpu/cpu0/cache/index%d", i);
      unsigned long level = read_sys_number (dir, "level");
      if (level < 1 || level > 7)
	continue;
      char p[128];
      snprintf (p, sizeof p, "%s/type", dir);
      int fd = open (p, O_RDONLY | O_CLOEXEC);
      if (fd >= 0)
	{
	  if (read (fd, t, sizeof t - 1) < 0)
	    t[0] = 0;
	  close (fd);
	}
      char c = t[0] == 'D' ? 'D' : t[0] == 'I' ? 'I' : t[0] == 'U' ? 'U' : 0;
      unsigned long size = read_sys_number (dir, "size");
      unsigned long line = read_sys_number (dir, "coherency_line_size");
      if (!c || !size || !line)
	continue;
      int n = snprintf (v + used, sizeof v - used, "%s%lu%c:%lu:%lu",
			used ? "," : "", level, c, size, line);
      if (n < 0 || (size_t) n >= sizeof v - used)
	break;
      used += n;
    }
#ifdef ROL_CACHEINFO_TEST
  /* a test build only: as if Linux had given a Cortex-A72's caches */
  if (!used)
    used = snprintf (v, sizeof v, "%s", ROL_CACHEINFO_TEST);
#endif
  if (!used)
    {
      /* arm64 Linux gives sizes only from the device tree or ACPI's
	 PPTT, which QEMU's virt machine leaves out: RISC OS then gives
	 its fallback (32K split level 1 caches, 64-byte lines) */
      say ("Processor caches: %s\n", "Linux doesn't give their sizes");
      return;
    }
  setenv ("ROL_CACHEINFO", v, 1);
  say ("Processor caches: %s\n", v);
}

/* The start-up screen: on the screen's text console (before RISC OS takes
   the screen over), "RISC OS on Linux" and its version, and a list of
   what's happening, each ticked off as it's done: the file system growing
   to fill the disc (the first start), the network, the clock, RISC OS
   starting. Messages still go to the serial port (say). */
#define SPLASH_MAX 8
static char splash_items[SPLASH_MAX][96];
static int splash_n, splash_done;
static char splash_version[48];

static void
splash_draw (void)
{
  int fd = open ("/dev/tty1", O_WRONLY | O_NOCTTY | O_CLOEXEC);
  if (fd < 0)
    return;
  struct winsize ws = { 0 };
  if (ioctl (fd, TIOCGWINSZ, &ws) || ws.ws_col < 40 || ws.ws_row < 12)
    ws.ws_col = 80, ws.ws_row = 25;
  char out[4096];
  int n = 0;
  /* black, quiet: no cursor, cleared; the title in bright white, the
     version and the finished steps in grey, the step under way in white
     after an amber marker */
  n += snprintf (out + n, sizeof out - n, "\033[?25l\033[0m\033[2J");
  int top = ws.ws_row / 2 - (splash_n + 5) / 2;
  if (top < 1)
    top = 1;
  int left = ws.ws_col / 2 - 32;
  if (left < 2)
    left = 2;
  n += snprintf (out + n, sizeof out - n, "\033[%d;%dH\033[1;97mRISC OS on Linux\033[0m", top, left);
  if (splash_version[0])
    n += snprintf (out + n, sizeof out - n, "\033[%d;%dH\033[90m%s\033[0m", top + 1, left, splash_version);
  char rule[65];
  memset (rule, '-', 64);
  rule[64] = 0;
  n += snprintf (out + n, sizeof out - n, "\033[%d;%dH\033[90m%s\033[0m", top + 2, left, rule);
  for (int i = 0; i < splash_n; i++)
    n += snprintf (out + n, sizeof out - n, "\033[%d;%dH%s", top + 4 + i, left,
		   i < splash_done ? "\033[32m*\033[0m  \033[90m" : "\033[33m>\033[0m  \033[97m"),
    n += snprintf (out + n, sizeof out - n, "%s\033[0m", splash_items[i]);
  if (n > 0 && write (fd, out, n) < 0) { }
  close (fd);
}

/* a new step (the one before it is done) */
static void
splash (const char *what)
{
  if (!splash_on)
    return;
  splash_done = splash_n;
  if (splash_n == SPLASH_MAX)
    {
      memmove (splash_items[0], splash_items[1], sizeof splash_items[0] * (SPLASH_MAX - 1));
      splash_n--;
      splash_done = splash_n;
    }
  snprintf (splash_items[splash_n++], sizeof splash_items[0], "%s", what);
  splash_draw ();
}

static void
splash_start (void)
{
  /* the version: riscos-support's, from dpkg (1.0.0006-1: 1.0.0006) */
  FILE *f = fopen ("/var/lib/dpkg/status", "re");
  if (f)
    {
      char line[256];
      int in = 0;
      while (fgets (line, sizeof line, f))
	{
	  if (!strncmp (line, "Package: ", 9))
	    in = !strcmp (line + 9, "riscos-support\n");
	  else if (in && !strncmp (line, "Version: ", 9))
	    {
	      line[strcspn (line, "-\n")] = 0;
	      snprintf (splash_version, sizeof splash_version, "Version %s", line + 9);
	      break;
	    }
	}
      fclose (f);
    }
  /* only the kernel's most urgent messages on the screen from now on (the
     generic kernel's built-in command line has no loglevel): they'd land on
     the start-up screen; all of them still go to kernel-log.txt */
  int pk = open ("/proc/sys/kernel/printk", O_WRONLY | O_CLOEXEC);
  if (pk >= 0)
    {
      if (write (pk, "2", 1) < 0) { }
      close (pk);
    }
  splash_on = 1;
  splash ("Starting");
}

/* back to an ordinary text screen (RISC OS takes it over, or has ended) */
static void
splash_end (void)
{
  if (!splash_on)
    return;
  splash_on = 0;
  int fd = open ("/dev/tty1", O_WRONLY | O_NOCTTY | O_CLOEXEC);
  if (fd >= 0)
    {
      const char *r = "\033[0m\033[2J\033[H\033[?25h";
      if (write (fd, r, strlen (r)) < 0) { }
      close (fd);
    }
}

int
main (void)
{
  if (getpid () != 1)
    return 1;
  mount ("proc", "/proc", "proc", 0, NULL);
  console_init ();
  mount ("sysfs", "/sys", "sysfs", 0, NULL);
  mount ("devtmpfs", "/dev", "devtmpfs", 0, NULL);	/* already, usually */
  /* pseudo-terminals: apt (Updates) runs dpkg on one, and without them
     says "Can not write log (Is /dev/pts mounted?)" */
  mkdir ("/dev/pts", 0755);
  mount ("devpts", "/dev/pts", "devpts", MS_NOSUID | MS_NOEXEC, "gid=5,mode=620,ptmxmode=666");
  symlink ("pts/ptmx", "/dev/ptmx");
  mkdir ("/dev/shm", 01777);
  mount ("tmpfs", "/dev/shm", "tmpfs", 0, "mode=1777");
  mount ("tmpfs", "/tmp", "tmpfs", 0, "mode=1777");
  mount ("tmpfs", "/run", "tmpfs", 0, "mode=755");
  mount (NULL, "/", NULL, MS_REMOUNT, NULL);
  previous_session ();
  kernel_log ();
  splash_start ();
  reset_root_password ();
  grow_root ();
  fat_logs ();
  if (sethostname ("riscos", 6)) { }
  /* overcommit: the port reserves big address ranges */
  int fd = open ("/proc/sys/vm/overcommit_memory", O_WRONLY);
  if (fd >= 0)
    {
      if (write (fd, "1", 1) < 0) { }
      close (fd);
    }
  /* ping: RISC OS's raw ICMP sockets are Linux's unprivileged ping sockets
     (the Internet module, from RISC OS 5.31-32), which Linux allows only
     for the groups in this range (as systemd sets it on other systems) */
  fd = open ("/proc/sys/net/ipv4/ping_group_range", O_WRONLY | O_CLOEXEC);
  if (fd >= 0)
    {
      if (write (fd, "0 2147483647", 12) < 0) { }
      close (fd);
    }

  setenv ("PATH", "/opt/riscos:/sbin:/bin", 1);
  setenv ("HOME", "/root", 1);
  setenv ("TERM", "linux", 1);
  setenv ("RISC_OS_IXFS_HardDisc4", "IXFS:$.riscos.HardDisc4", 1);
  setenv ("RISC_OS_Alias_IXFSBoot", "/<IXFS$HardDisc4>.!Boot", 1);

  /* the host name: Linux's (rol-netd sets it from /riscos/net/config) */
  char host[64] = "riscos";
  {
    char cb[2048];
    int fd = open ("/riscos/net/config", O_RDONLY | O_CLOEXEC);
    ssize_t n = fd >= 0 ? read (fd, cb, sizeof cb - 1) : -1;
    if (fd >= 0)
      close (fd);
    cb[n > 0 ? n : 0] = 0;
    char *h = strstr (cb, "hostname=");
    if (h && (h == cb || h[-1] == '\n') && h[9] && h[9] != '\n')
      snprintf (host, sizeof host, "%.*s", (int) strcspn (h + 9, "\r\n"), h + 9);
  }
  if (sethostname (host, strlen (host))) { }
  setenv ("RISC_OS_Inet_HostName", host, 1);
  if (access ("/dev/vdb", F_OK) == 0)
    job_mode ();
  host_job ();
  read_model ();
  video_core ();
  int wdk = strstr (model, "Windows Dev Kit") != NULL;
  /* a real monitor (only its own modes; others scaled): a Pi, the Dev Kit */
  int pi = strstr (model, "Raspberry Pi") != NULL || wdk;
  if (wdk)
    wdk_firmware ();
  restore_time ();
  modules_up ();
  splash ("Starting the network");
  network_up ();
  time_daemon ();
  battery_daemon ();
  cmd_up ();
  sound_up ();
  /* ROBench's processor tests as a native Linux program, for comparing
     with RISC OS's: create HardDisc4.NativeBench (e.g. *Create
     <IXFS$HardDisc4>.NativeBench) and restart; the results are written to
     HardDisc4.NativeResults before RISC OS starts, and NativeBench removed. */
  if (access ("/riscos/HardDisc4/NativeBench", F_OK) == 0)
    {
      unlink ("/riscos/HardDisc4/NativeBench");
      say ("Running ROBench natively (a few minutes)...\n", "");
      setenv ("ROBENCH_MACHINE", model[0] ? model : "this VM", 1);
      pid_t b = fork ();
      if (b == 0)
	{
	  int null = open ("/dev/null", O_RDWR);
	  dup2 (null, 0);
	  dup2 (null, 1);
	  dup2 (null, 2);
	  execl ("/opt/riscos/robench-native", "robench-native", "-o",
		 "/riscos/HardDisc4/NativeResults,fff", (char *) NULL);
	  _exit (127);
	}
      if (b > 0)
	waitpid (b, NULL, 0);
      sync ();
    }
  /* Native or QEMU: /riscos/native says "on", "off" or "auto" (the
     default): auto runs RISC OS straight on the processor when it can run
     32-bit ARM programs (a Pi 4 or 5; not Apple's processors), which
     /opt/riscos/a32test finds out. */
  int native = 0;
  {
    char nb[16] = "auto";
    int fd = open ("/riscos/native", O_RDONLY | O_CLOEXEC);
    ssize_t n = fd >= 0 ? read (fd, nb, sizeof nb - 1) : -1;
    if (fd >= 0)
      close (fd);
    if (n >= 0)
      nb[n] = 0;
    if (!strncmp (nb, "on", 2))
      native = 1;
    else if (strncmp (nb, "off", 3))
      {
	pid_t t = fork ();
	if (t == 0)
	  {
	    execl ("/opt/riscos/a32test", "a32test", (char *) NULL);
	    _exit (127);
	  }
	int ts;
	native = t > 0 && waitpid (t, &ts, 0) == t && WIFEXITED (ts)
		 && WEXITSTATUS (ts) == 0;
      }
    if (native)
      {
	/* the port maps from 0x1000 */
	int mfd = open ("/proc/sys/vm/mmap_min_addr", O_WRONLY | O_CLOEXEC);
	if (mfd >= 0)
	  {
	    if (write (mfd, "4096", 4) < 0) { }
	    close (mfd);
	  }
      }
  }
  splash ("Starting RISC OS");
  say (native ? "Starting RISC OS (native)...\n"
	      : "Starting RISC OS...\n", "");
  /* natively, NativeSupport (the test bed's: what its QEMU does for code
     loaded from disc) before HardDisc4's !Boot */
  if (native && access ("/opt/riscos/NativeBoot,feb", F_OK) == 0)
    setenv ("RISC_OS_Alias_IXFSBoot", "Obey IXFS:$.opt.riscos.NativeBoot", 1);
  /* NativeSupport's fault reports in log.txt (as start-riscos.sh --debug
     does): create HardDisc4.NativeDebug (*Create <IXFS$HardDisc4>.NativeDebug)
     and restart; delete it to stop them. */
  if (native && access ("/riscos/HardDisc4/NativeDebug", F_OK) == 0)
    {
      setenv ("RISC_OS_NativeSupport_Debug", "faults", 1);
      say ("NativeSupport debug reports on (HardDisc4.NativeDebug)\n", "");
    }
  /* Logical address space: the port keeps RISC OS below 2GB unless it's
     given --highmem, and every dynamic area reserves its maximum size
     there (up to the 1GB the port says it has), so a few big ones (Iris's
     WebKit) fill it. Natively, on a 64-bit kernel, a 32-bit program has
     4GB: use it, unless /riscos/highmem says "off". */
  int highmem = native;
  {
    int fd = open ("/riscos/highmem", O_RDONLY | O_CLOEXEC);
    if (fd >= 0)
      {
	char hb[8] = "";
	if (read (fd, hb, sizeof hb - 1) > 0 && !strncmp (hb, "off", 3))
	  highmem = 0;
	close (fd);
      }
  }
  set_ram_size (native);
  set_cache_info ();
  media_setup ();
  loader_mount ();
  if (protect_on ())
    protect_setup ();
  time_t t0 = time (NULL);
  int pfd[2];
  if (pipe2 (pfd, O_CLOEXEC))
    pfd[0] = pfd[1] = -1;
  pid_t pid = fork ();
  if (pid == 0)
    {
      int null = open ("/dev/null", O_RDWR);
      dup2 (null, 0);
      if (pfd[1] >= 0)
	{
	  dup2 (pfd[1], 1);
	  dup2 (pfd[1], 2);
	}
      setsid ();
      if (chdir ("/riscos")) { }
      /* -n on a Pi: a real monitor, so only its own modes (others scaled) */
      char *argv[10], **a = argv;
      *a++ = "rol-fb";
      if (pi)
	*a++ = "-n";
      *a++ = "--";
      if (!native)
	*a++ = "/opt/riscos/qemu-arm-riscos";
      *a++ = "/opt/riscos/RISCOS.IMG";
      if (highmem)
	*a++ = "--highmem";
      *a++ = "--nvram";
      *a++ = "/riscos/HardDisc4/!Boot/Loader/CMOS";
      *a = NULL;
      execv ("/opt/riscos/rol-fb", argv);
      _exit (127);
    }
  close (pfd[1]);
  /* RISC OS's (and rol-fb's) messages: to /riscos/log.txt and the serial port */
  int log = open ("/riscos/log.txt", O_WRONLY | O_CREAT | O_TRUNC | O_NOFOLLOW | O_CLOEXEC, 0644);
  int ser = open (console_dev, O_WRONLY | O_NOCTTY | O_CLOEXEC);
  int status = 0;
  for (;;)
    {
      struct pollfd p = { pfd[0], POLLIN, 0 };
      if (pfd[0] >= 0 && poll (&p, 1, 1000) > 0)
	{
	  char buf[4096];
	  ssize_t n = read (pfd[0], buf, sizeof buf);
	  if (n > 0)
	    {
	      if (log >= 0 && write (log, buf, n) < 0) { }
	      if (ser >= 0 && write (ser, buf, n) < 0) { }
	    }
	  else if (n == 0)
	    {
	      close (pfd[0]);
	      pfd[0] = -1;
	    }
	}
      else if (pfd[0] < 0)
	sleep (1);
      int ws;
      pid_t w;
      int done = 0;
      while ((w = waitpid (-1, &ws, WNOHANG)) > 0)
	if (w == pid)
	  {
	    status = WIFEXITED (ws) ? WEXITSTATUS (ws) : 128 + WTERMSIG (ws);
	    done = 1;
	  }
      if (done || (w < 0 && errno == ECHILD))
	break;
    }
  if (log >= 0)
    close (log);
  if (status == 100)
    {
      /* HAL_Reset with a restart (Ctrl+Break, the Shutdown box's
	 Restart, *Reset): restart the machine, as on real hardware. */
      splash ("RISC OS is restarting: saving the clock and the logs");
      save_time ();
      sync ();
      fat_logs_stop ();
      fat_logs_once ();
      say ("RISC OS is restarting the machine.\n", "");
      sync ();
      end_reason = "ended: RISC OS asked for a restart (Ctrl+Break, Restart, *Reset, or a reset after an error)";
      machine_off (RB_AUTOBOOT);
    }
  int quick = time (NULL) - t0 < 20;
  if (!quick)
    splash ("RISC OS has ended: saving the clock and the logs, then switching off");
  save_time ();
  sync ();
  fat_logs_stop ();
  fat_logs_once ();
  if (quick)
    {
      splash_end ();
      char s[16];
      snprintf (s, sizeof s, "%d", status);
      say ("\nRISC OS stopped (status %s). The last of /riscos/log.txt:\n\n", s);
      show_log ();
      say ("\nPowering off in 60 seconds.\n", "");
      sleep (60);
    }
  else
    say ("RISC OS has ended: powering off.\n", "");
  {
    static char why[96];
    snprintf (why, sizeof why, "ended: RISC OS ended (status %d)%s, then Linux switched off",
	      status, quick ? " straight after starting" : "");
    end_reason = why;
  }
  sync ();
  machine_off (RB_POWER_OFF);
  return 0;
}
