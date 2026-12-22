/* rol-netd: the network for the RISC OS for Linux images, controlled from
 * RISC OS.
 *
 * RISC OS's Configure plug-in (LinuxNet) writes the settings to
 * /riscos/net/config, and reads what the network is doing from
 * /riscos/net/status, which this rewrites every two seconds:
 *
 *   config (key=value lines; missing keys take the defaults shown)
 *     interface=auto      auto, wired, wifi or off (auto: wired if it has a
 *                         link, else Wi-Fi if a network is set)
 *     mode=dhcp           dhcp or manual
 *     address= netmask= gateway= dns=      for manual (dns: up to three,
 *                         separated by commas or spaces)
 *     hostname=riscos
 *     wifi_ssid= wifi_psk= wifi_country=GB
 *     wifi_powersave=off  on: let the Wi-Fi save power between packets.
 *                         Off by default: some Wi-Fi (the Pinebook Pro's
 *                         Broadcom) drops its connection with it on.
 *     wifi_pmf=on         off: no protected management frames and plain
 *                         WPA-PSK only (ieee80211w=0, no WPA-PSK-SHA256).
 *                         To try where a network is joined and then
 *                         dropped, over and over: some Wi-Fi chips'
 *                         firmware (Broadcom's) and some access points
 *                         don't agree on them.
 *
 *   status: interface, type, mac, link, state, address, netmask, gateway,
 *     dns, lease, rx, tx, ssid, signal, freq, interfaces, message, time
 *
 *   firewall, vpn, fwstatus, vpnstatus: the firewall and the VPN (see
 *     "the firewall (nftables) and the VPN (OpenVPN)" below)
 *
 *   request: "fwdump" writes the firewall's rules as the kernel has them
 *     (nft list ruleset) to /riscos/net/fwrules; "scan" asks for a Wi-Fi
 *     scan; the networks found go to
 *     /riscos/net/scan, one per line: signal (dBm) TAB security TAB name
 *
 * Wi-Fi is wpa_supplicant's (/opt/riscos/wpa_supplicant, nl80211), run by
 * this and spoken to through its control socket. Run as "rol-netd" by init;
 * "rol-netd -d DIR -r FILE" uses DIR instead of /riscos/net and FILE
 * instead of /etc/resolv.conf (for testing); -n, -o and -R: nft,
 * openvpn and /run/rol-vpn elsewhere.
 *
 * What happens (links up and down, addresses, wpa_supplicant) goes to
 * /riscos/net/log.txt, with wpa_supplicant's own messages in
 * /run/wpa_supplicant.log; init copies both to the FAT partition's LOGS.
 *
 * Copyright (c) 2026 Andrew Youll. MIT licence. */
#define _GNU_SOURCE
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <net/if.h>
#include <net/route.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <linux/netlink.h>
#include <linux/rtnetlink.h>

static const char *dir = "/riscos/net";
static const char *wpa_bin = "/opt/riscos/wpa_supplicant";
static const char *resolv = "/etc/resolv.conf";

static double
now (void)
{
  struct timespec t;
  clock_gettime (CLOCK_MONOTONIC, &t);
  return t.tv_sec + t.tv_nsec / 1e9;
}

static void
path (char *buf, size_t n, const char *leaf)
{
  snprintf (buf, n, "%s/%s", dir, leaf);
}

/* write a whole file by way of a temporary one, so readers never see half */
static void
put_file (const char *leaf, const char *text)
{
  char p[300], t[310];
  path (p, sizeof p, leaf);
  snprintf (t, sizeof t, "%s.new", p);
  unlink (t);
  int fd = open (t, O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0644);
  if (fd < 0)
    return;
  size_t len = strlen (text);
  if (write (fd, text, len) != (ssize_t) len) { }
  close (fd);
  rename (t, p);
}

static int
read_small (const char *p, char *buf, size_t n)
{
  int fd = open (p, O_RDONLY | O_CLOEXEC);
  if (fd < 0)
    return -1;
  ssize_t r = read (fd, buf, n - 1);
  close (fd);
  buf[r > 0 ? r : 0] = 0;
  return r > 0 ? (int) r : 0;
}

static long long
read_num (const char *fmt, const char *ifn)
{
  char p[200], b[32];
  snprintf (p, sizeof p, fmt, ifn);
  return read_small (p, b, sizeof b) > 0 ? atoll (b) : -1;
}

/* --- the settings ------------------------------------------------------ */

struct config
{
  char interface[16], mode[16], address[32], netmask[32], gateway[32],
       dns[100], hostname[64], ssid[64], psk[100], country[8], powersave[8], pmf[8];
};

static void
config_defaults (struct config *c)
{
  memset (c, 0, sizeof *c);
  strcpy (c->interface, "auto");
  strcpy (c->mode, "dhcp");
  strcpy (c->hostname, "riscos");
  strcpy (c->country, "GB");
}

static void
config_read (struct config *c)
{
  char p[300], buf[2048];
  config_defaults (c);
  path (p, sizeof p, "config");
  if (read_small (p, buf, sizeof buf) < 0)
    return;
  for (char *l = strtok (buf, "\r\n"); l; l = strtok (NULL, "\r\n"))
    {
      char *v = strchr (l, '=');
      if (!v)
        continue;
      *v++ = 0;
      struct { const char *k; char *f; size_t n; } keys[] = {
        { "interface", c->interface, sizeof c->interface },
        { "mode", c->mode, sizeof c->mode },
        { "address", c->address, sizeof c->address },
        { "netmask", c->netmask, sizeof c->netmask },
        { "gateway", c->gateway, sizeof c->gateway },
        { "dns", c->dns, sizeof c->dns },
        { "hostname", c->hostname, sizeof c->hostname },
        { "wifi_ssid", c->ssid, sizeof c->ssid },
        { "wifi_psk", c->psk, sizeof c->psk },
        { "wifi_country", c->country, sizeof c->country },
        { "wifi_powersave", c->powersave, sizeof c->powersave },
        { "wifi_pmf", c->pmf, sizeof c->pmf },
      };
      for (size_t i = 0; i < sizeof keys / sizeof keys[0]; i++)
        if (!strcmp (l, keys[i].k))
          snprintf (keys[i].f, keys[i].n, "%s", v);
    }
  for (char *s = c->interface; *s; s++)
    *s = (char) tolower ((unsigned char) *s);
  for (char *s = c->mode; *s; s++)
    *s = (char) tolower ((unsigned char) *s);
  if (!c->hostname[0])
    strcpy (c->hostname, "riscos");
}

/* --- interfaces -------------------------------------------------------- */

static int sock = -1;           /* for the ioctls */

static int
is_wireless (const char *ifn)
{
  char p[200];
  struct stat st;
  snprintf (p, sizeof p, "/sys/class/net/%s/wireless", ifn);
  if (stat (p, &st) == 0)
    return 1;
  snprintf (p, sizeof p, "/sys/class/net/%s/phy80211", ifn);
  return stat (p, &st) == 0;
}

/* on a USB socket (an adapter someone plugged in), not built into the
   machine */
static int
is_usb (const char *ifn)
{
  char p[200], l[300];
  snprintf (p, sizeof p, "/sys/class/net/%s/device/subsystem", ifn);
  ssize_t n = readlink (p, l, sizeof l - 1);
  if (n <= 0)
    return 0;
  l[n] = 0;
  const char *b = strrchr (l, '/');
  return !strcmp (b ? b + 1 : l, "usb");
}

static int if_up (const char *ifn, int up);

/* the Ethernet-type interfaces (not lo, sit0 and the like): "eth0 wlan0".
   WIRED and WIFI are the ones to use when there are several:
   - wired: the first (in name order) with a link; none has: the first.
     With PROBE each is brought up first, since an interface that is down
     shows no link;
   - Wi-Fi: a USB adapter before the machine's own (whoever plugs one in
     wants it used), then name order. */
static void
list_interfaces (char *wired, char *wifi, char *all, size_t n, int probe)
{
  wired[0] = wifi[0] = all[0] = 0;
  DIR *d = opendir ("/sys/class/net");
  struct dirent *e;
  char names[16][IFNAMSIZ];
  int count = 0;
  while (d && (e = readdir (d)) && count < 16)
    {
      if (e->d_name[0] == '.')
        continue;
      if (read_num ("/sys/class/net/%s/type", e->d_name) != 1)
        continue;
      snprintf (names[count++], IFNAMSIZ, "%.15s", e->d_name);
    }
  if (d)
    closedir (d);
  /* in name order, so eth0 comes before eth1 */
  qsort (names, count, IFNAMSIZ, (int (*) (const void *, const void *)) strcmp);
  int wired_link = 0, wifi_usb = 0, nwired = 0;
  for (int i = 0; i < count; i++)
    if (!is_wireless (names[i]))
      nwired++;
  for (int i = 0; i < count; i++)
    {
      int w = is_wireless (names[i]);
      if (w)
        {
          int usb = is_usb (names[i]);
          if (!wifi[0] || (usb && !wifi_usb))
            {
              snprintf (wifi, IFNAMSIZ, "%.15s", names[i]);
              wifi_usb = usb;
            }
        }
      else
        {
          if (probe && nwired > 1)
            if_up (names[i], 1);
          int link = read_num ("/sys/class/net/%s/carrier", names[i]) == 1;
          if (!wired[0] || (link && !wired_link))
            {
              snprintf (wired, IFNAMSIZ, "%.15s", names[i]);
              wired_link = link;
            }
        }
      size_t l = strlen (all);
      snprintf (all + l, n - l, "%s%s", l ? " " : "", names[i]);
    }
}

static int
if_up (const char *ifn, int up)
{
  struct ifreq r = { 0 };
  snprintf (r.ifr_name, IFNAMSIZ, "%s", ifn);
  if (ioctl (sock, SIOCGIFFLAGS, &r))
    return -1;
  if (up)
    r.ifr_flags |= IFF_UP;
  else
    r.ifr_flags &= ~IFF_UP;
  return ioctl (sock, SIOCSIFFLAGS, &r);
}

static int
if_addr (const char *ifn, unsigned long req, uint32_t a)
{
  struct ifreq r = { 0 };
  snprintf (r.ifr_name, IFNAMSIZ, "%s", ifn);
  struct sockaddr_in *sin = (struct sockaddr_in *) &r.ifr_addr;
  sin->sin_family = AF_INET;
  sin->sin_addr.s_addr = a;
  return ioctl (sock, req, &r);
}

static int
default_route (const char *ifn, uint32_t gw, int add)
{
  struct rtentry rt = { 0 };
  struct sockaddr_in *a;
  a = (struct sockaddr_in *) &rt.rt_dst; a->sin_family = AF_INET;
  a = (struct sockaddr_in *) &rt.rt_genmask; a->sin_family = AF_INET;
  a = (struct sockaddr_in *) &rt.rt_gateway; a->sin_family = AF_INET;
  a->sin_addr.s_addr = gw;
  rt.rt_flags = RTF_UP | RTF_GATEWAY;
  rt.rt_dev = (char *) ifn;
  return ioctl (sock, add ? SIOCADDRT : SIOCDELRT, &rt);
}

static void
get_mac (const char *ifn, uint8_t mac[6])
{
  struct ifreq r = { 0 };
  memset (mac, 0, 6);
  snprintf (r.ifr_name, IFNAMSIZ, "%s", ifn);
  if (!ioctl (sock, SIOCGIFHWADDR, &r))
    memcpy (mac, r.ifr_hwaddr.sa_data, 6);
}

/* --- the address in use ------------------------------------------------ */

static struct
{
  char ifn[IFNAMSIZ];           /* the interface set up, or "" */
  uint32_t ip, mask, gw, dns[3];
  int ndns;
  double expires;               /* DHCP: when the lease ends (0: manual) */
  char domain[64];              /* DHCP's domain name (option 15), or "" */
} cur;

/* the VPN's name servers (pushed by its server), used instead of the
   network's while it's connected so names aren't looked up outside it */
static struct
{
  int connected, ndns;
  uint32_t dns[3];
} vdns;

static int
dns_list (const uint32_t **d)
{
  if (vdns.connected && vdns.ndns)
    {
      *d = vdns.dns;
      return vdns.ndns;
    }
  *d = cur.dns;
  return cur.ndns;
}

static void
write_resolv (void)
{
  char text[256] = "", a[INET_ADDRSTRLEN];
  const uint32_t *dns;
  int ndns = dns_list (&dns);
  for (int i = 0; i < ndns; i++)
    {
      inet_ntop (AF_INET, &dns[i], a, sizeof a);
      size_t l = strlen (text);
      snprintf (text + l, sizeof text - l, "nameserver %s\n", a);
    }
  if (cur.domain[0])
    {
      size_t l = strlen (text);
      snprintf (text + l, sizeof text - l, "search %s\n", cur.domain);
    }
  int f = open (resolv, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
  if (f >= 0)
    {
      if (write (f, text, strlen (text)) < 0) { }
      close (f);
    }
}

static void
unconfigure (void)
{
  if (!cur.ifn[0])
    return;
  if (cur.gw)
    default_route (cur.ifn, cur.gw, 0);
  if (cur.ip)
    if_addr (cur.ifn, SIOCSIFADDR, 0);
  memset (&cur, 0, sizeof cur);
}

static void
configure (const char *ifn, uint32_t ip, uint32_t mask, uint32_t gw,
           const uint32_t *dns, int ndns, double expires, const char *domain)
{
  if (strcmp (cur.ifn, ifn) || cur.ip != ip || cur.mask != mask || cur.gw != gw)
    {
      unconfigure ();
      if_addr (ifn, SIOCSIFADDR, ip);
      if_addr (ifn, SIOCSIFNETMASK, mask);
      if (gw)
        default_route (ifn, gw, 1);
    }
  snprintf (cur.ifn, sizeof cur.ifn, "%s", ifn);
  cur.ip = ip;
  cur.mask = mask;
  cur.gw = gw;
  cur.ndns = ndns;
  memcpy (cur.dns, dns, sizeof cur.dns);
  cur.expires = expires;
  snprintf (cur.domain, sizeof cur.domain, "%s", domain);
  write_resolv ();
}

/* --- DHCP -------------------------------------------------------------- */

struct dhcp { uint8_t op, htype, hlen, hops; uint32_t xid; uint16_t secs, flags;
  uint32_t ciaddr, yiaddr, siaddr, giaddr; uint8_t chaddr[16]; uint8_t sname[64];
  uint8_t file[128]; uint32_t magic; uint8_t opt[312]; } __attribute__ ((packed));

enum { D_IDLE, D_DISCOVER, D_REQUEST, D_BOUND, D_RENEW };

static struct
{
  int state, fd, tries;
  char ifn[IFNAMSIZ];
  uint8_t mac[6];
  uint32_t xid, offer, server;
  double next;                  /* when to send (again) */
  double renew;                 /* bound: when to renew */
} dh = { .fd = -1 };

static void
dhcp_stop (void)
{
  if (dh.fd >= 0)
    close (dh.fd);
  dh.fd = -1;
  dh.state = D_IDLE;
  dh.ifn[0] = 0;
}

static int
dhcp_open (const char *ifn)
{
  int u = socket (AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0);
  if (u < 0)
    return -1;
  int one = 1;
  setsockopt (u, SOL_SOCKET, SO_BROADCAST, &one, sizeof one);
  setsockopt (u, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
  setsockopt (u, SOL_SOCKET, SO_BINDTODEVICE, ifn, strlen (ifn) + 1);
  struct sockaddr_in me = { .sin_family = AF_INET, .sin_port = htons (68) };
  if (bind (u, (struct sockaddr *) &me, sizeof me))
    {
      close (u);
      return -1;
    }
  return u;
}

static void
dhcp_send (int type, uint32_t ciaddr, uint32_t req_ip, uint32_t server,
           const char *hostname)
{
  struct dhcp d = { 0 };
  d.op = 1; d.htype = 1; d.hlen = 6; d.xid = dh.xid;
  d.flags = ciaddr ? 0 : htons (0x8000);
  d.ciaddr = ciaddr;
  memcpy (d.chaddr, dh.mac, 6);
  d.magic = htonl (0x63825363);
  uint8_t *o = d.opt;
  *o++ = 53; *o++ = 1; *o++ = (uint8_t) type;
  if (req_ip) { *o++ = 50; *o++ = 4; memcpy (o, &req_ip, 4); o += 4; }
  if (server) { *o++ = 54; *o++ = 4; memcpy (o, &server, 4); o += 4; }
  size_t hl = strlen (hostname);
  if (hl > 60)
    hl = 60;
  *o++ = 12; *o++ = (uint8_t) hl; memcpy (o, hostname, hl); o += hl;
  *o++ = 55; *o++ = 4; *o++ = 1; *o++ = 3; *o++ = 6; *o++ = 51;
  *o++ = 255;
  struct sockaddr_in to = { .sin_family = AF_INET, .sin_port = htons (67),
                            .sin_addr.s_addr = INADDR_BROADCAST };
  sendto (dh.fd, &d, sizeof d, 0, (struct sockaddr *) &to, sizeof to);
}

static char message[200];

/* The network's log: /riscos/net/log.txt (new at each start, up to 256 KB) */
static void path (char *p, size_t n, const char *name);
static void
netlog (const char *fmt, ...)
{
  static FILE *f;
  static long written;
  if (!f)
    {
      char p[300];
      path (p, sizeof p, "log.txt");
      f = fopen (p, "w");
      if (!f)
        return;
    }
  if (written > 256 * 1024)
    return;
  struct timespec t;
  clock_gettime (CLOCK_MONOTONIC, &t);
  va_list ap;
  va_start (ap, fmt);
  written += fprintf (f, "[%6ld.%01ld] ", (long) t.tv_sec, t.tv_nsec / 100000000);
  written += vfprintf (f, fmt, ap);
  written += fprintf (f, "\n");
  va_end (ap);
  fflush (f);
}

static void
say (const char *fmt, ...)
{
  char m[sizeof message];
  va_list ap;
  va_start (ap, fmt);
  vsnprintf (m, sizeof m, fmt, ap);
  va_end (ap);
  if (strcmp (m, message))
    netlog ("%s", m);
  strcpy (message, m);
}

static void
dhcp_start (const char *ifn)
{
  dhcp_stop ();
  dh.fd = dhcp_open (ifn);
  if (dh.fd < 0)
    {
      say ("Can't use DHCP on %s: %s", ifn, strerror (errno));
      return;
    }
  snprintf (dh.ifn, sizeof dh.ifn, "%s", ifn);
  get_mac (ifn, dh.mac);
  dh.xid = (uint32_t) time (NULL) ^ (uint32_t) getpid () ^
           (uint32_t) (dh.mac[5] << 24 | dh.mac[4] << 16 | dh.mac[3] << 8 | dh.mac[2]);
  dh.state = D_DISCOVER;
  dh.tries = 0;
  dh.next = 0;
  say ("Asking for an address (DHCP) on %s", ifn);
}

/* time passing: send what's due */
static void
dhcp_tick (const char *hostname)
{
  double t = now ();
  if (dh.state == D_IDLE || dh.fd < 0)
    return;
  if (dh.state == D_BOUND)
    {
      if (t >= dh.renew)
        {
          dh.state = D_RENEW;
          dh.tries = 0;
          dh.next = 0;
          dh.xid++;
        }
      else
        return;
    }
  if (dh.state == D_RENEW && cur.expires && t >= cur.expires)
    {
      unconfigure ();
      say ("The DHCP lease on %s ran out", dh.ifn);
      dh.state = D_DISCOVER;
      dh.tries = 0;
      dh.next = 0;
    }
  if (t < dh.next)
    return;
  /* 2, 4, 8, 16, then every 30 seconds */
  double wait = dh.tries < 4 ? 2 << dh.tries : 30;
  dh.tries++;
  dh.next = t + wait;
  if (dh.state == D_DISCOVER)
    {
      if (dh.tries == 5)
        say ("No answer from a DHCP server on %s (still asking)", dh.ifn);
      dhcp_send (1, 0, 0, 0, hostname);
    }
  else if (dh.state == D_REQUEST)
    {
      if (dh.tries > 3)
        {
          dh.state = D_DISCOVER;
          dh.tries = 0;
          dh.next = 0;
          return;
        }
      dhcp_send (3, 0, dh.offer, dh.server, hostname);
    }
  else if (dh.state == D_RENEW)
    dhcp_send (3, cur.ip, 0, 0, hostname);
}

static void
dhcp_input (const char *hostname)
{
  struct dhcp d;
  ssize_t n = recv (dh.fd, &d, sizeof d, MSG_DONTWAIT);
  if (n < 240 || d.op != 2 || d.xid != dh.xid || d.magic != htonl (0x63825363)
      || memcmp (d.chaddr, dh.mac, 6))
    return;
  int type = 0;
  uint32_t mask = htonl (0xFFFFFF00), gw = 0, server = 0, dns[3] = { 0 };
  int ndns = 0;
  uint32_t lease = 0;
  char domain[64] = "";
  for (uint8_t *o = d.opt; o + 1 < (uint8_t *) &d + n && *o != 255;)
    {
      if (*o == 0) { o++; continue; }
      uint8_t code = o[0], len = o[1], *v = o + 2;
      if (v + len > (uint8_t *) &d + n)
        break;
      if (code == 53 && len >= 1) type = v[0];
      if (code == 1 && len >= 4) memcpy (&mask, v, 4);
      if (code == 3 && len >= 4) memcpy (&gw, v, 4);
      if (code == 6)
        for (int i = 0; i + 4 <= len && ndns < 3; i += 4)
          memcpy (&dns[ndns++], v + i, 4);
      if (code == 54 && len >= 4) memcpy (&server, v, 4);
      /* the domain name, which RISC OS's own DHCP puts in Inet$LocalDomain:
         the Resolver adds it to a name it can't find (with none, it adds
         "localhost", which name servers answer with 127.0.0.1); a name's
         characters only, no trailing dot or NUL */
      if (code == 15 && len >= 1)
        {
          int k = 0;
          for (int i = 0; i < len && k < (int) sizeof domain - 1; i++)
            if (isalnum (v[i]) || v[i] == '-' || v[i] == '.')
              domain[k++] = v[i];
            else
              break;
          while (k && domain[k - 1] == '.')
            k--;
          domain[k] = 0;
        }
      if (code == 51 && len >= 4) lease = (uint32_t) v[0] << 24 | v[1] << 16 | v[2] << 8 | v[3];
      o += 2 + len;
    }
  if (dh.state == D_DISCOVER && type == 2)
    {
      dh.offer = d.yiaddr;
      dh.server = server;
      dh.state = D_REQUEST;
      dh.tries = 0;
      dh.next = 0;
      dhcp_tick (hostname);
    }
  else if ((dh.state == D_REQUEST || dh.state == D_RENEW) && type == 5)
    {
      if (!lease || lease > 0x7FFFFFFF)
        lease = 0x7FFFFFFF;
      double t = now ();
      configure (dh.ifn, d.yiaddr, mask, gw, dns, ndns, t + lease, domain);
      dh.state = D_BOUND;
      dh.renew = t + lease / 2.0;
      char a[INET_ADDRSTRLEN];
      inet_ntop (AF_INET, &d.yiaddr, a, sizeof a);
      say ("%s has address %s (DHCP)", dh.ifn, a);
    }
  else if ((dh.state == D_REQUEST || dh.state == D_RENEW) && type == 6)
    {
      /* NAK: start again */
      unconfigure ();
      dh.state = D_DISCOVER;
      dh.tries = 0;
      dh.next = 0;
      dh.xid++;
    }
}

/* --- Wi-Fi: wpa_supplicant --------------------------------------------- */

static struct
{
  pid_t pid;
  char ifn[IFNAMSIZ];
  int ctrl;                     /* our end of its control socket */
  char local[108];
  double started;
  char conf_text[1024];         /* what its configuration says */
  int scanning;
  double scan_asked;
  int ps_set;                   /* power saving set since the link came up */
} wpa = { .ctrl = -1 };

static void
wpa_close_ctrl (void)
{
  if (wpa.ctrl >= 0)
    {
      close (wpa.ctrl);
      unlink (wpa.local);
    }
  wpa.ctrl = -1;
}

static void
wpa_stop (void)
{
  wpa_close_ctrl ();
  if (wpa.pid > 0)
    {
      kill (wpa.pid, SIGTERM);
      for (int i = 0; i < 30 && waitpid (wpa.pid, NULL, WNOHANG) == 0; i++)
        usleep (100000);
      kill (wpa.pid, SIGKILL);
      waitpid (wpa.pid, NULL, WNOHANG);
    }
  wpa.pid = 0;
  wpa.ifn[0] = 0;
}

static void
hex (char *out, const char *s)
{
  for (; *s; s++, out += 2)
    sprintf (out, "%02x", (unsigned char) *s);
  *out = 0;
}

static void
wpa_conf_text (const struct config *c, char *t, size_t n)
{
  char country[8] = "";
  for (int i = 0; c->country[i] && i < 2; i++)
    country[i] = (char) toupper ((unsigned char) c->country[i]);
  int l = snprintf (t, n, "ctrl_interface=/run/wpa_supplicant\nupdate_config=0\n%s%s%s",
                    country[0] ? "country=" : "", country, country[0] ? "\n" : "");
  if (!c->ssid[0])
    return;
  char ssid[140];
  hex (ssid, c->ssid);
  size_t pl = strlen (c->psk);
  int hexpsk = pl == 64 && strspn (c->psk, "0123456789abcdefABCDEF") == 64;
  const char *km = !strcasecmp (c->pmf, "off")
    ? "key_mgmt=WPA-PSK\n ieee80211w=0" : "key_mgmt=WPA-PSK WPA-PSK-SHA256\n ieee80211w=1";
  if (!pl)
    snprintf (t + l, n - l, "network={\n ssid=%s\n scan_ssid=1\n key_mgmt=NONE\n}\n", ssid);
  else if (hexpsk)
    snprintf (t + l, n - l, "network={\n ssid=%s\n scan_ssid=1\n %s\n psk=%s\n}\n", ssid, km, c->psk);
  else
    snprintf (t + l, n - l, "network={\n ssid=%s\n scan_ssid=1\n %s\n psk=\"%s\"\n}\n", ssid, km, c->psk);
}

static int
wpa_open_ctrl (void)
{
  if (wpa.ctrl >= 0)
    return 0;
  int s = socket (AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC, 0);
  if (s < 0)
    return -1;
  struct sockaddr_un me = { .sun_family = AF_UNIX }, it = { .sun_family = AF_UNIX };
  snprintf (wpa.local, sizeof wpa.local, "/run/rol-netd-%d", (int) getpid ());
  unlink (wpa.local);
  snprintf (me.sun_path, sizeof me.sun_path, "%s", wpa.local);
  snprintf (it.sun_path, sizeof it.sun_path, "/run/wpa_supplicant/%s", wpa.ifn);
  if (bind (s, (struct sockaddr *) &me, sizeof me)
      || connect (s, (struct sockaddr *) &it, sizeof it))
    {
      close (s);
      unlink (wpa.local);
      return -1;
    }
  wpa.ctrl = s;
  return 0;
}

/* a command and its reply (unsolicited "<3>..." event messages skipped) */
static int
wpa_cmd (const char *cmd, char *reply, size_t n)
{
  reply[0] = 0;
  if (wpa_open_ctrl ())
    return -1;
  /* drop anything left over */
  char junk[4096];
  while (recv (wpa.ctrl, junk, sizeof junk, MSG_DONTWAIT) > 0)
    ;
  if (send (wpa.ctrl, cmd, strlen (cmd), 0) < 0)
    {
      wpa_close_ctrl ();
      return -1;
    }
  double end = now () + 2;
  while (now () < end)
    {
      struct pollfd p = { wpa.ctrl, POLLIN, 0 };
      if (poll (&p, 1, 200) <= 0)
        continue;
      ssize_t r = recv (wpa.ctrl, reply, n - 1, 0);
      if (r < 0)
        break;
      reply[r] = 0;
      if (reply[0] == '<')
        continue;
      return 0;
    }
  reply[0] = 0;
  return -1;
}

static void
wpa_start (const char *ifn, const struct config *c)
{
  wpa_stop ();
  mkdir ("/run/wpa_supplicant", 0700);
  wpa_conf_text (c, wpa.conf_text, sizeof wpa.conf_text);
  int fd = open ("/run/wpa_supplicant.conf", O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
  if (fd >= 0)
    {
      if (write (fd, wpa.conf_text, strlen (wpa.conf_text)) < 0) { }
      close (fd);
    }
  snprintf (wpa.ifn, sizeof wpa.ifn, "%s", ifn);
  if (access (wpa_bin, X_OK))
    {
      static int told;
      if (!told++)
        {
          netlog ("Can't start Wi-Fi: %s: %s", wpa_bin, strerror (errno));
          say ("Can't start Wi-Fi: %s: %s", wpa_bin, strerror (errno));
        }
      return;
    }
  if_up (ifn, 1);
  pid_t p = fork ();
  if (p == 0)
    {
      int null = open ("/dev/null", O_RDWR);
      int log = open ("/run/wpa_supplicant.log", O_WRONLY | O_CREAT | O_TRUNC, 0644);
      dup2 (null, 0);
      dup2 (log >= 0 ? log : null, 1);
      dup2 (log >= 0 ? log : null, 2);
      execl (wpa_bin, "wpa_supplicant", "-t", "-Dnl80211", "-i", ifn,
             "-c", "/run/wpa_supplicant.conf", (char *) NULL);
      _exit (127);
    }
  wpa.pid = p > 0 ? p : 0;
  wpa.started = now ();
  wpa.ps_set = 0;
  netlog ("wpa_supplicant started on %s%s%s", ifn, c->ssid[0] ? " for " : "",
          c->ssid);
  if (p < 0)
    say ("Can't start wpa_supplicant: %s", strerror (errno));
}

/* settings changed: tell it (or start it if it isn't running) */
static void
wpa_update (const char *ifn, const struct config *c)
{
  char t[1024];
  wpa_conf_text (c, t, sizeof t);
  if (wpa.pid > 0 && !strcmp (wpa.ifn, ifn) && !strcmp (t, wpa.conf_text))
    return;
  if (wpa.pid > 0 && !strcmp (wpa.ifn, ifn))
    {
      int fd = open ("/run/wpa_supplicant.conf", O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
      if (fd >= 0)
        {
          if (write (fd, t, strlen (t)) < 0) { }
          close (fd);
        }
      char r[64];
      strcpy (wpa.conf_text, t);
      if (!wpa_cmd ("RECONFIGURE", r, sizeof r) && !strncmp (r, "OK", 2))
        return;
    }
  wpa_start (ifn, c);
}

static int
kv (const char *text, const char *key, char *out, size_t n)
{
  size_t kl = strlen (key);
  for (const char *l = text; l && *l; l = strchr (l, '\n') ? strchr (l, '\n') + 1 : NULL)
    if (!strncmp (l, key, kl) && l[kl] == '=')
      {
        const char *v = l + kl + 1;
        size_t len = strcspn (v, "\n");
        if (len >= n)
          len = n - 1;
        memcpy (out, v, len);
        out[len] = 0;
        return 0;
      }
  out[0] = 0;
  return -1;
}

struct net { int signal; char flags[160], ssid[100]; };

static int
net_cmp (const void *a, const void *b)
{
  return ((const struct net *) b)->signal - ((const struct net *) a)->signal;
}

static void
wpa_scan_results (void)
{
  static char r[16384];
  if (wpa_cmd ("SCAN_RESULTS", r, sizeof r))
    return;
  static struct net nets[64];
  int count = 0;
  /* bssid / frequency / signal level / flags / ssid */
  char *save = NULL;
  for (char *l = strtok_r (r, "\n", &save); l; l = strtok_r (NULL, "\n", &save))
    {
      char *f[5] = { 0 };
      int i = 0;
      for (char *p = l; i < 5; i++)
        {
          f[i] = p;
          char *tab = i < 4 ? strchr (p, '\t') : NULL;
          if (!tab)
            break;
          *tab = 0;
          p = tab + 1;
        }
      if (i < 4 || !f[4] || !f[4][0] || !strncmp (l, "bssid", 5))
        continue;
      int sig = atoi (f[2]);
      int j;
      for (j = 0; j < count; j++)
        if (!strcmp (nets[j].ssid, f[4]))
          break;
      if (j < count)
        {
          if (sig > nets[j].signal)
            nets[j].signal = sig;
          continue;
        }
      if (count == 64)
        continue;
      nets[count].signal = sig;
      snprintf (nets[count].ssid, sizeof nets[count].ssid, "%s", f[4]);
      const char *sec = strstr (f[3], "SAE") && !strstr (f[3], "PSK") ? "WPA3"
                      : strstr (f[3], "EAP") ? "Enterprise"
                      : strstr (f[3], "WPA2") || strstr (f[3], "RSN") ? "WPA2"
                      : strstr (f[3], "WPA") ? "WPA"
                      : strstr (f[3], "WEP") ? "WEP" : "Open";
      snprintf (nets[count].flags, sizeof nets[count].flags, "%s", sec);
      count++;
    }
  qsort (nets, count, sizeof nets[0], net_cmp);
  static char out[8192];
  int l = snprintf (out, sizeof out, "# %d networks\n", count);
  for (int i = 0; i < count && l < (int) sizeof out - 200; i++)
    l += snprintf (out + l, sizeof out - l, "%d\t%s\t%s\n", nets[i].signal,
                   nets[i].flags, nets[i].ssid);
  put_file ("scan", out);
}

/* --- "rol0": one name for the interface in use ---------------------------
   RISC OS's programs know the network by one driver name, which doesn't
   change when a cable comes or goes (LanManFS asks for its address by the
   name in Inet$EtherType). Linux's interface changes (eth0, wlan0, a USB
   adapter), so the one in use also gets the alternative name "rol0"
   (rtnetlink link properties, Linux 5.5 on), moved whenever rol-netd moves
   to another; init sets Inet$EtherType to it. Every lookup by name
   (SIOCGIFADDR and the rest, if_nametoindex) takes an alternative name. */
#define ROL_ALTNAME "rol0"

static int
altname_op (int type, int index)
{
  int fd = socket (AF_NETLINK, SOCK_RAW | SOCK_CLOEXEC, NETLINK_ROUTE);
  if (fd < 0)
    return -errno;
  struct
  {
    struct nlmsghdr nh;
    struct ifinfomsg ifi;
    char attrs[64];
  } req;
  memset (&req, 0, sizeof req);
  struct rtattr *list = (struct rtattr *) req.attrs;
  struct rtattr *name = (struct rtattr *) RTA_DATA (list);
  name->rta_type = IFLA_ALT_IFNAME;
  name->rta_len = RTA_LENGTH (sizeof ROL_ALTNAME);
  memcpy (RTA_DATA (name), ROL_ALTNAME, sizeof ROL_ALTNAME);
  list->rta_type = IFLA_PROP_LIST | NLA_F_NESTED;
  list->rta_len = RTA_LENGTH (RTA_ALIGN (name->rta_len));
  req.ifi.ifi_family = AF_UNSPEC;
  req.ifi.ifi_index = index;
  req.nh.nlmsg_type = type;
  req.nh.nlmsg_flags = NLM_F_REQUEST | NLM_F_ACK
                       | (type == RTM_NEWLINKPROP ? NLM_F_CREATE | NLM_F_EXCL : 0);
  req.nh.nlmsg_len = NLMSG_LENGTH (sizeof req.ifi) + RTA_ALIGN (list->rta_len);
  struct sockaddr_nl to = { .nl_family = AF_NETLINK };
  int err = 0;
  if (sendto (fd, &req, req.nh.nlmsg_len, 0, (struct sockaddr *) &to, sizeof to) < 0)
    err = -errno;
  else
    {
      char buf[512];
      ssize_t n = recv (fd, buf, sizeof buf, 0);
      struct nlmsghdr *h = (struct nlmsghdr *) buf;
      if (n < 0)
        err = -errno;
      else if (n >= (ssize_t) NLMSG_LENGTH (sizeof (int)) && h->nlmsg_type == NLMSG_ERROR)
        err = ((struct nlmsgerr *) NLMSG_DATA (h))->error;
    }
  close (fd);
  return err;
}

/* give "rol0" to IFN (none: take it away) */
static void
altname_move (const char *ifn)
{
  static int failed_have = -1, failed_want = -1;
  int have = (int) if_nametoindex (ROL_ALTNAME);
  int want = ifn[0] ? (int) if_nametoindex (ifn) : 0;
  if (have == want || (have == failed_have && want == failed_want))
    return;   /* (a failure is tried again only when something changes) */
  failed_have = failed_want = -1;
  if (have > 0)
    {
      int e = altname_op (RTM_DELLINKPROP, have);
      if (e)
        {
          netlog ("Can't take the name " ROL_ALTNAME " away: %s", strerror (-e));
          failed_have = have, failed_want = want;
        }
    }
  if (want > 0)
    {
      int e = altname_op (RTM_NEWLINKPROP, want);
      if (e)
        {
          netlog ("Can't name %s " ROL_ALTNAME ": %s", ifn, strerror (-e));
          failed_have = have, failed_want = want;
        }
      else
        netlog ("%s is " ROL_ALTNAME " (Inet$EtherType)", ifn);
    }
}

/* --- the main loop ----------------------------------------------------- */

static struct config conf;
static time_t conf_mtime = -1;
static char want_ifn[IFNAMSIZ]; /* the interface we're using */
static char state[32] = "starting";

static void
status_write (const char *all, const char *type)
{
  char s[2048], a[INET_ADDRSTRLEN];
  int l = 0;
#define ADD(...) l += snprintf (s + l, sizeof s - l, __VA_ARGS__)
  ADD ("interface=%s\ntype=%s\n", want_ifn, type);
  uint8_t mac[6] = { 0 };
  if (want_ifn[0])
    get_mac (want_ifn, mac);
  ADD ("mac=%02x:%02x:%02x:%02x:%02x:%02x\n", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
  int carrier = want_ifn[0] ? (int) read_num ("/sys/class/net/%s/carrier", want_ifn) : 0;
  ADD ("link=%s\nstate=%s\nmode=%s\n", carrier == 1 ? "up" : "down", state, conf.mode);
  inet_ntop (AF_INET, &cur.ip, a, sizeof a);
  ADD ("address=%s\n", cur.ip ? a : "");
  inet_ntop (AF_INET, &cur.mask, a, sizeof a);
  ADD ("netmask=%s\n", cur.ip ? a : "");
  inet_ntop (AF_INET, &cur.gw, a, sizeof a);
  ADD ("gateway=%s\ndns=", cur.gw ? a : "");
  const uint32_t *dns;
  int ndns = dns_list (&dns);
  for (int i = 0; i < ndns; i++)
    {
      inet_ntop (AF_INET, &dns[i], a, sizeof a);
      ADD ("%s%s", i ? " " : "", a);
    }
  ADD ("\ndomain=%s\nlease=%ld\n", cur.domain, cur.expires ? (long) (cur.expires - now ()) : 0L);
  ADD ("rx=%lld\ntx=%lld\n",
       want_ifn[0] ? read_num ("/sys/class/net/%s/statistics/rx_bytes", want_ifn) : 0,
       want_ifn[0] ? read_num ("/sys/class/net/%s/statistics/tx_bytes", want_ifn) : 0);
  char ssid[100] = "", sig[16] = "", freq[16] = "";
  if (wpa.pid > 0 && !strcmp (wpa.ifn, want_ifn))
    {
      static char r[2048];
      if (!wpa_cmd ("STATUS", r, sizeof r))
        {
          char st[32];
          kv (r, "wpa_state", st, sizeof st);
          if (!strcmp (st, "COMPLETED"))
            {
              kv (r, "ssid", ssid, sizeof ssid);
              kv (r, "freq", freq, sizeof freq);
              if (!wpa_cmd ("SIGNAL_POLL", r, sizeof r))
                kv (r, "RSSI", sig, sizeof sig);
            }
        }
    }
  ADD ("ssid=%s\nsignal=%s\nfreq=%s\n", ssid, sig, freq);
  ADD ("interfaces=%s\nhostname=%s\nmessage=%s\ntime=%ld\n", all, conf.hostname,
       message, (long) time (NULL));
#undef ADD
  put_file ("status", s);
}

static int
parse_ip (const char *s, uint32_t *a)
{
  struct in_addr in;
  if (!s[0] || inet_pton (AF_INET, s, &in) != 1)
    return -1;
  *a = in.s_addr;
  return 0;
}

static void
apply_manual (const char *ifn)
{
  uint32_t ip, mask, gw = 0, dns[3] = { 0 };
  int ndns = 0;
  if (parse_ip (conf.address, &ip))
    {
      say ("Manual: the address \"%s\" isn't one", conf.address);
      unconfigure ();
      return;
    }
  if (parse_ip (conf.netmask, &mask))
    mask = htonl (0xFFFFFF00);
  if (conf.gateway[0] && parse_ip (conf.gateway, &gw))
    gw = 0;
  char d[100];
  snprintf (d, sizeof d, "%s", conf.dns);
  for (char *t = strtok (d, ", "); t && ndns < 3; t = strtok (NULL, ", "))
    if (!parse_ip (t, &dns[ndns]))
      ndns++;
  configure (ifn, ip, mask, gw, dns, ndns, 0, "");
  say ("%s has address %s (manual)", ifn, conf.address);
}

/* --- the firewall (nftables) and the VPN (OpenVPN) ---------------------

   Configure's Linux firewall and Linux VPN plug-ins write these, and read
   fwstatus and vpnstatus back:

   firewall (key=value; all off unless enabled=on)
     enabled=off         on: the rules below are used
     incoming=block      block: only what's allowed comes in (replies to
                         RISC OS's own connections always do); allow: all
     outgoing=allow      block: RISC OS (not Linux's own services, such
                         as Updates) reaches only what's allowed
     allow_in=           services let in: sharefs, lanman, web, vnc, ssh, ftp
     allow_out=          services let out: web, mail, news, ftp, sharefs,
                         lanman, time (name servers and DHCP always)
     lan=off             on: anything to and from the local network
     ping=on             on: answer pings
     log=off             on: blocked connections go to the kernel's log
     advanced=off        on: the rule= lines, and /riscos/net/firewall.nft
     rule=DIR ACTION PROTO PORTS ADDRESS   in or out, allow or block,
                         tcp, udp or any, ports (80,443,6000-6010) or any,
                         an address (192.168.1.0/24) or any; checked
                         first, in order
   firewall.nft: nftables' own rules, included as they are (advanced=on)

   vpn
     enabled=off         on: connect, and stay connected
     profile=NAME        /riscos/net/vpnprofiles/NAME: an OpenVPN profile
                         (.ovpn), such as NordVPN's
     user= password=     the VPN service's user name and password
     killswitch=on       on: nothing leaves except through the VPN while
                         enabled=on, connected or not
     lan=on              (kill switch) the local network is still reached

   The firewall is the nftables table "rol" (inet, or ip where the kernel
   has no IPv6), replaced as a whole each time. OpenVPN is Debian's
   (/usr/sbin/openvpn), run by this as root with a copy of the profile
   without what would run programs or load plug-ins (RISC OS writes the
   profiles; it runs as "riscos"). Its packets carry mark 0x524f4c, which
   the kill switch lets out; its log is /run/rol-vpn/log. */

#define FW_MARK 0x524f4c
static const char *nft_bin = "/usr/sbin/nft";
static const char *ovpn_bin = "/usr/sbin/openvpn";
static const char *vpn_run = "/run/rol-vpn";

struct fwconf
{
  int enabled, in_block, out_block, lan, ping, log, advanced;
  char allow_in[128], allow_out[128];
  int nrules;
  char rules[16][100];
};

struct vpnconf
{
  int enabled, killswitch, lan;
  char profile[128], user[128], password[128];
};

static struct fwconf fw;
static struct vpnconf vc;
static time_t fw_mtime = -1, vpn_mtime = -1, nft_mtime = -1;

static struct
{
  pid_t pid;
  int connected, authfail, failed;
  double restart_at, started;
  off_t logpos;
  char server[64], address[32], message[160], state[16];
} vpn;

static int
onoff (const char *v)
{
  return !strcasecmp (v, "on") || !strcasecmp (v, "yes") || !strcmp (v, "1");
}

/* read a key=value file into callbacks */
static int
kv_file (const char *leaf, char *buf, size_t n, time_t *mt)
{
  char p[300];
  struct stat st;
  path (p, sizeof p, leaf);
  *mt = stat (p, &st) == 0 ? st.st_mtime : 0;
  int fd = open (p, O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
  if (fd < 0)
    {
      buf[0] = 0;
      return -1;
    }
  ssize_t r = read (fd, buf, n - 1);
  close (fd);
  buf[r > 0 ? r : 0] = 0;
  return 0;
}

static void
fw_read (struct fwconf *f)
{
  char buf[4096];
  time_t mt;
  memset (f, 0, sizeof *f);
  f->in_block = 1;
  f->ping = 1;
  kv_file ("firewall", buf, sizeof buf, &mt);
  for (char *l = strtok (buf, "\r\n"); l; l = strtok (NULL, "\r\n"))
    {
      char *v = strchr (l, '=');
      if (!v)
        continue;
      *v++ = 0;
      if (!strcmp (l, "enabled")) f->enabled = onoff (v);
      else if (!strcmp (l, "incoming")) f->in_block = strcasecmp (v, "allow") != 0;
      else if (!strcmp (l, "outgoing")) f->out_block = !strcasecmp (v, "block");
      else if (!strcmp (l, "lan")) f->lan = onoff (v);
      else if (!strcmp (l, "ping")) f->ping = onoff (v);
      else if (!strcmp (l, "log")) f->log = onoff (v);
      else if (!strcmp (l, "advanced")) f->advanced = onoff (v);
      else if (!strcmp (l, "allow_in")) snprintf (f->allow_in, sizeof f->allow_in, "%s", v);
      else if (!strcmp (l, "allow_out")) snprintf (f->allow_out, sizeof f->allow_out, "%s", v);
      else if (!strcmp (l, "rule") && f->nrules < 16)
        snprintf (f->rules[f->nrules++], sizeof f->rules[0], "%s", v);
    }
}

static void
vpn_read (struct vpnconf *c)
{
  char buf[2048];
  time_t mt;
  memset (c, 0, sizeof *c);
  c->killswitch = 1;
  c->lan = 1;
  kv_file ("vpn", buf, sizeof buf, &mt);
  for (char *l = strtok (buf, "\r\n"); l; l = strtok (NULL, "\r\n"))
    {
      char *v = strchr (l, '=');
      if (!v)
        continue;
      *v++ = 0;
      if (!strcmp (l, "enabled")) c->enabled = onoff (v);
      else if (!strcmp (l, "killswitch")) c->killswitch = onoff (v);
      else if (!strcmp (l, "lan")) c->lan = onoff (v);
      else if (!strcmp (l, "profile")) snprintf (c->profile, sizeof c->profile, "%s", v);
      else if (!strcmp (l, "user")) snprintf (c->user, sizeof c->user, "%s", v);
      else if (!strcmp (l, "password")) snprintf (c->password, sizeof c->password, "%s", v);
    }
  /* RISC OS's name for it (uk123/nordvpn/com/udp) or Linux's */
  for (char *s = c->profile; *s; s++)
    if (*s == '/')
      *s = '.';
}

/* --- the ruleset --- */

static const struct service
{
  const char *name, *tcp, *udp;
} services_in[] = {
  { "sharefs", NULL, "32768-32772" },           /* ShareFS, Freeway (AUN) */
  { "lanman", "139, 445", "137, 138" },         /* NetBIOS: LanManFS's names */
  { "web", "80, 443", NULL },
  { "vnc", "5900-5901", NULL },
  { "ssh", "22", NULL },
  { "ftp", "21", NULL },
  { NULL, NULL, NULL }
}, services_out[] = {
  { "web", "80, 443, 8080", "443" },
  { "mail", "25, 110, 143, 465, 587, 993, 995", NULL },
  { "news", "119, 563", NULL },
  { "ftp", "20, 21", NULL },
  { "sharefs", NULL, "32768-32772" },
  { "lanman", "139, 445", "137, 138" },
  { "time", NULL, "123" },
  { NULL, NULL, NULL }
};

static int
has_word (const char *list, const char *w)
{
  char b[128];
  snprintf (b, sizeof b, "%s", list);
  for (char *t = strtok (b, ", "); t; t = strtok (NULL, ", "))
    if (!strcasecmp (t, w))
      return 1;
  return 0;
}

static int
only (const char *s, const char *ok)
{
  if (!*s)
    return 0;
  for (; *s; s++)
    if (!strchr (ok, *s))
      return 0;
  return 1;
}

/* a rule= line as nftables, or -1 if it isn't one (only these characters
   reach nft, so a rule can't be more than a rule) */
static int
rule_nft (const char *r, int out, int inet, char *o, size_t n)
{
  char b[100], *w[6];
  int nw = 0;
  snprintf (b, sizeof b, "%s", r);
  for (char *t = strtok (b, " \t"); t && nw < 6; t = strtok (NULL, " \t"))
    w[nw++] = t;
  if (nw != 5)
    return -1;
  for (int i = 0; i < 5; i++)
    for (char *s = w[i]; *s; s++)
      *s = (char) tolower ((unsigned char) *s);
  int isout = !strcmp (w[0], "out");
  if (!isout && strcmp (w[0], "in"))
    return -1;
  if (isout != out)
    return 1;
  int allow = !strcmp (w[1], "allow");
  if (!allow && strcmp (w[1], "block"))
    return -1;
  const char *proto = w[2];
  if (strcmp (proto, "tcp") && strcmp (proto, "udp") && strcmp (proto, "any"))
    return -1;
  char ports[64] = "";
  if (strcmp (w[3], "any"))
    {
      if (!only (w[3], "0123456789,-") || strlen (w[3]) > 60)
        return -1;
      /* "80,443" -> "{ 80, 443 }" */
      int l = snprintf (ports, sizeof ports, "{ ");
      for (char *s = w[3]; *s && l < 60; s++)
        l += *s == ',' ? snprintf (ports + l, sizeof ports - l, ", ")
                       : snprintf (ports + l, sizeof ports - l, "%c", *s);
      snprintf (ports + l, sizeof ports - l, " }");
    }
  char addr[80] = "";
  if (strcmp (w[4], "any"))
    {
      int v6 = strchr (w[4], ':') != NULL;
      if (!only (w[4], "0123456789abcdef.:/") || (v6 && !inet))
        return -1;
      snprintf (addr, sizeof addr, "%s %s %s ", v6 ? "ip6" : "ip", out ? "daddr" : "saddr", w[4]);
    }
  char pr[96] = "";
  if (ports[0] && strcmp (proto, "any"))
    snprintf (pr, sizeof pr, "%s dport %s ", proto, ports);
  else if (ports[0])
    snprintf (pr, sizeof pr, "meta l4proto { tcp, udp } th dport %s ", ports);
  else if (strcmp (proto, "any"))
    snprintf (pr, sizeof pr, "meta l4proto %s ", proto);
  snprintf (o, n, "    %s%s%s\n", addr, pr,
            allow ? "accept" : out ? "reject" : "drop");
  return 0;
}

#define LAN4 "{ 10.0.0.0/8, 172.16.0.0/12, 192.168.0.0/16, 169.254.0.0/16 }"

/* the whole ruleset for nft -f, or "" if there's nothing to do */
static void
ruleset (char *t, size_t n, int inet, int with_custom, int *nbad)
{
  int l = 0;
#define R(...) l += snprintf (t + l, n - l > 0 ? n - l : 0, __VA_ARGS__)
  const char *fam = inet ? "inet" : "ip";
  int ks = vc.enabled && vc.killswitch;
  *nbad = 0;
  t[0] = 0;
  R ("table %s rol\ndelete table %s rol\n", fam, fam);
  if (!fw.enabled && !ks)
    return;
  R ("table %s rol {\n", fam);

  /* coming in */
  if (fw.enabled)
    {
      R ("  chain input {\n    type filter hook input priority filter; policy %s;\n",
         fw.in_block ? "drop" : "accept");
      R ("    iif \"lo\" accept\n    ct state established,related accept\n    ct state invalid drop\n");
      R ("    udp sport 67 udp dport 68 accept\n");
      if (inet)
        R ("    icmpv6 type { nd-neighbor-solicit, nd-neighbor-advert, nd-router-advert, packet-too-big } accept\n");
      R ("    icmp type { destination-unreachable, time-exceeded } accept\n");
      if (fw.advanced)
        for (int i = 0; i < fw.nrules; i++)
          {
            char o[200];
            int r = rule_nft (fw.rules[i], 0, inet, o, sizeof o);
            if (r == 0)
              R ("%s", o);
            else if (r < 0)
              ++*nbad;
          }
      if (fw.ping)
        {
          R ("    icmp type echo-request limit rate 10/second accept\n");
          if (inet)
            R ("    icmpv6 type echo-request limit rate 10/second accept\n");
        }
      if (fw.lan)
        {
          R ("    ip saddr " LAN4 " accept\n");
          if (inet)
            R ("    ip6 saddr { fe80::/10, fc00::/7 } accept\n");
        }
      for (const struct service *s = services_in; s->name; s++)
        if (has_word (fw.allow_in, s->name))
          {
            if (s->tcp)
              R ("    tcp dport { %s } accept\n", s->tcp);
            if (s->udp)
              R ("    udp dport { %s } accept\n", s->udp);
          }
      if (fw.log && fw.in_block)
        {
          /* not broadcasts (RISC OS's own Freeway and mDNS come back) */
          R ("    meta pkttype { broadcast, multicast } drop\n");
          R ("    limit rate 6/minute log prefix \"rol-fw in: \"\n");
        }
      R ("  }\n");
    }

  /* going out: the firewall's rules, then (a chain of its own, which a
     packet must pass as well) the VPN's kill switch */
  if (fw.enabled && (fw.out_block || fw.advanced))
    {
      R ("  chain output {\n    type filter hook output priority filter; policy accept;\n");
      R ("    oif \"lo\" accept\n    ct state established,related accept\n");
      if (fw.advanced)
        for (int i = 0; i < fw.nrules; i++)
          {
            char o[200];
            int r = rule_nft (fw.rules[i], 1, inet, o, sizeof o);
            if (r == 0)
              R ("%s", o);
            else if (r < 0)
              ++*nbad;
          }
      if (fw.out_block)
        {
          /* Linux's own services (Updates, the clock, OpenVPN) aren't
             RISC OS's: they always go */
          R ("    meta skuid 0 accept\n");
          R ("    meta l4proto { tcp, udp } th dport 53 accept\n    udp dport 67 accept\n");
          R ("    icmp type echo-request accept\n");
          if (inet)
            R ("    icmpv6 type { echo-request, nd-neighbor-solicit, nd-neighbor-advert, nd-router-solicit } accept\n");
          if (fw.lan)
            {
              R ("    ip daddr " LAN4 " accept\n");
              R ("    ip daddr 224.0.0.0/4 accept\n    ip daddr 255.255.255.255 accept\n");
              if (inet)
                R ("    ip6 daddr { fe80::/10, fc00::/7, ff00::/8 } accept\n");
            }
          for (const struct service *s = services_out; s->name; s++)
            if (has_word (fw.allow_out, s->name))
              {
                if (s->tcp)
                  R ("    tcp dport { %s } accept\n", s->tcp);
                if (s->udp)
                  R ("    udp dport { %s } accept\n", s->udp);
              }
          if (fw.log)
            R ("    limit rate 6/minute log prefix \"rol-fw out: \"\n");
          R ("    reject\n");
        }
      R ("  }\n");
    }
  if (ks)
    {
      /* OpenVPN's own packets, the tunnel, Linux's (root's) look-ups of
         the VPN server and DHCP; RISC OS's names only through the tunnel
         (unless it gives no name servers) */
      R ("  chain killswitch {\n    type filter hook output priority filter + 10; policy accept;\n");
      R ("    oif \"lo\" accept\n");
      R ("    meta mark 0x%x accept\n    oifname \"tun*\" accept\n", FW_MARK);
      R ("    meta skuid 0 meta l4proto { tcp, udp } th dport 53 accept\n");
      R ("    udp sport 68 udp dport 67 accept\n");
      if (vc.lan)
        {
          if (!(vpn.connected && !vdns.ndns))
            R ("    ip daddr " LAN4 " meta l4proto { tcp, udp } th dport 53 reject\n");
          R ("    ip daddr " LAN4 " accept\n");
          R ("    ip daddr 224.0.0.0/4 accept\n    ip daddr 255.255.255.255 accept\n");
          if (inet)
            R ("    ip6 daddr { fe80::/10, fc00::/7, ff00::/8 } accept\n");
        }
      if (inet)
        R ("    icmpv6 type { nd-neighbor-solicit, nd-neighbor-advert, nd-router-solicit } accept\n");
      if (fw.enabled && fw.log)
        R ("    limit rate 6/minute log prefix \"rol-vpn kill: \"\n");
      R ("    reject\n  }\n");
    }
  R ("}\n");
  if (with_custom)
    {
      char p[300];
      path (p, sizeof p, "firewall.nft");
      R ("include \"%s\"\n", p);
    }
#undef R
}

/* the tables firewall.nft makes, so they go when it's no longer used */
static char custom_tables[512];

static void
custom_tables_note (const char *file)
{
  char b[8192], *e;
  custom_tables[0] = 0;
  if (read_small (file, b, sizeof b) <= 0)
    return;
  for (char *l = b; l && *l; l = e)
    {
      e = strchr (l, '\n');
      if (e)
        *e++ = 0;
      char fam[16], name[40];
      while (*l == ' ' || *l == '\t')
        l++;
      if (sscanf (l, "table %15s %39[A-Za-z0-9_-]", fam, name) == 2 && only (fam, "abcdefghijklmnopqrstuvwxyz46")
          && strcmp (name, "rol"))
        {
          size_t n = strlen (custom_tables);
          char t[80];
          snprintf (t, sizeof t, "%s %s\n", fam, name);
          if (!strstr (custom_tables, t) && n + strlen (t) < sizeof custom_tables)
            strcat (custom_tables, t);
        }
    }
}

static void
custom_tables_drop (char *t, size_t n)
{
  size_t l = strlen (t);
  char b[512];
  snprintf (b, sizeof b, "%s", custom_tables);
  for (char *x = strtok (b, "\n"); x; x = strtok (NULL, "\n"))
    l += snprintf (t + l, l < n ? n - l : 0, "table %s\ndelete table %s\n", x, x);
  custom_tables[0] = 0;
}

/* run a program, its output (the first of it) to OUT; its exit status */
static int
run (char *const argv[], char *out, size_t n)
{
  int pp[2];
  if (pipe2 (pp, O_CLOEXEC))
    return -1;
  pid_t p = fork ();
  if (p == 0)
    {
      dup2 (pp[1], 1);
      dup2 (pp[1], 2);
      int nul = open ("/dev/null", O_RDONLY);
      dup2 (nul, 0);
      execv (argv[0], argv);
      _exit (127);
    }
  close (pp[1]);
  size_t l = 0;
  ssize_t r;
  char junk[256];
  while ((r = read (pp[0], l + 1 < n ? out + l : junk,
                    l + 1 < n ? n - 1 - l : sizeof junk)) > 0)
    if (l + 1 < n)
      l += r;
  close (pp[0]);
  out[l] = 0;
  int st = 0;
  if (p < 0 || waitpid (p, &st, 0) < 0)
    return -1;
  return WIFEXITED (st) ? WEXITSTATUS (st) : 128;
}

static char fw_message[200], fw_state[16] = "off";

/* nft's complaint, in one line: "LEAF line N: what" (from the first
   "FILE:LINE:COLS: Error: what" line) */
static void
nft_error (const char *out, const char *leaf, char *e, size_t n)
{
  const char *l = out, *er = NULL;
  for (const char *p = out; *p; p = strchr (p, '\n') ? strchr (p, '\n') + 1 : p + strlen (p))
    if ((er = strstr (p, "Error: ")) && (!strchr (p, '\n') || er < strchr (p, '\n')))
      {
        l = p;
        break;
      }
    else
      er = NULL;
  if (!er)
    {
      snprintf (e, n, "%.*s", (int) strcspn (out, "\n"), out);
      return;
    }
  er += 7;
  int len = (int) strcspn (er, "\n");
  const char *c = strchr (l, ':');
  int line = c && c < er ? atoi (c + 1) : 0;
  size_t ll = strlen (leaf);
  if (line && c - l >= (long) ll && !strncmp (c - ll, leaf, ll))
    snprintf (e, n, "%s line %d: %.*s", leaf, line, len, er);
  else
    snprintf (e, n, "%.*s", len, er);
}

static void
fwstatus_write (void)
{
  char s[512];
  snprintf (s, sizeof s, "state=%s\nkillswitch=%s\nmessage=%s\ntime=%ld\n", fw_state,
            vc.enabled && vc.killswitch ? (vpn.connected ? "on" : "blocking") : "off",
            fw_message, (long) time (NULL));
  put_file ("fwstatus", s);
}

static void
firewall_apply (void)
{
  static char t[16384];
  char out[400], p[300], cp[300];
  int inet = access ("/proc/sys/net/ipv6", F_OK) == 0 || getenv ("ROL_NETD_INET"), nbad;
  path (cp, sizeof cp, "firewall.nft");
  struct stat st;
  int custom = fw.enabled && fw.advanced && lstat (cp, &st) == 0
               && S_ISREG (st.st_mode) && st.st_size > 0;
  ruleset (t, sizeof t, inet, custom, &nbad);
  if (custom)
    custom_tables_note (cp);
  else
    custom_tables_drop (t, sizeof t);
  snprintf (p, sizeof p, "%s/rules.nft", vpn_run);
  mkdir (vpn_run, 0700);
  int f = open (p, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
  if (f >= 0)
    {
      if (write (f, t, strlen (t)) < 0) { }
      close (f);
    }
  int on = fw.enabled || (vc.enabled && vc.killswitch);
  static int made;                /* the table "rol" may be there */
  if (!on && !made && !custom_tables[0])
    {
      strcpy (fw_state, "off");
      strcpy (fw_message, "Off");
      fwstatus_write ();
      return;
    }
  if (access (nft_bin, X_OK))
    {
      strcpy (fw_state, on ? "error" : "off");
      snprintf (fw_message, sizeof fw_message, on ? "nftables isn't installed (Updates installs it)" : "");
      fwstatus_write ();
      return;
    }
  char *argv[] = { (char *) nft_bin, "-f", p, NULL };
  int r = run (argv, out, sizeof out);
  if (r && custom)
    {
      /* the user's own rules wouldn't go in: the rest without them */
      char first[160];
      nft_error (out, "firewall.nft", first, sizeof first);
      ruleset (t, sizeof t, inet, 0, &nbad);
      custom_tables_drop (t, sizeof t);
      f = open (p, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
      if (f >= 0)
        {
          if (write (f, t, strlen (t)) < 0) { }
          close (f);
        }
      r = run (argv, out, sizeof out);
      if (!r)
        {
          made = 1;
          strcpy (fw_state, "on");
          snprintf (fw_message, sizeof fw_message, "firewall.nft has an error, so it isn't used: %.140s", first);
          netlog ("firewall: firewall.nft not used: %s", first);
          fwstatus_write ();
          return;
        }
    }
  if (r)
    {
      char e[160];
      nft_error (out, "rules.nft", e, sizeof e);
      snprintf (out, sizeof out, "%s", e);
      strcpy (fw_state, "error");
      if (strstr (out, "not supported") || strstr (out, "No such file or directory"))
        snprintf (fw_message, sizeof fw_message, "This Linux kernel has no nftables: update it (Updates)");
      else
        snprintf (fw_message, sizeof fw_message, "nft: %.150s", out);
      netlog ("firewall: nft failed (%d): %s", r, out);
    }
  else
    {
      made = on;
      strcpy (fw_state, on ? "on" : "off");
      if (!fw.enabled && on)
        snprintf (fw_message, sizeof fw_message, "Off (the VPN's kill switch is on)");
      else if (!fw.enabled)
        snprintf (fw_message, sizeof fw_message, "Off");
      else
        snprintf (fw_message, sizeof fw_message, "On: incoming %s, outgoing %s%s%s",
                  fw.in_block ? "blocked unless allowed" : "allowed",
                  fw.out_block ? "only as allowed" : "allowed",
                  nbad ? " (rules not understood: " : "", nbad ? "some)" : "");
      netlog ("firewall: %s%s", fw_message,
              vc.enabled && vc.killswitch ? "; VPN kill switch" : "");
    }
  fwstatus_write ();
}

/* --- OpenVPN --- */

static void
vpnstatus_write (void)
{
  char s[1024], d[64] = "", a[INET_ADDRSTRLEN];
  for (int i = 0; i < vdns.ndns; i++)
    {
      inet_ntop (AF_INET, &vdns.dns[i], a, sizeof a);
      size_t l = strlen (d);
      snprintf (d + l, sizeof d - l, "%s%s", i ? " " : "", a);
    }
  snprintf (s, sizeof s, "state=%s\nprofile=%s\nserver=%s\naddress=%s\ndns=%s\nmessage=%s\ntime=%ld\n",
            vpn.state, vc.profile, vpn.connected ? vpn.server : "",
            vpn.connected ? vpn.address : "", vpn.connected ? d : "", vpn.message,
            (long) time (NULL));
  put_file ("vpnstatus", s);
}

/* the profile without what would run programs, load plug-ins or write
   files, and without what this sets itself */
static int
profile_copy (const char *src, const char *dst, int *wants_auth)
{
  static const char *drop[] = {
    "up", "down", "route-up", "route-pre-down", "ipchange", "tls-verify",
    "learn-address", "client-connect", "client-disconnect", "auth-user-pass-verify",
    "plugin", "script-security", "management", "management-client-user",
    "management-client-group", "management-hold", "management-query-passwords",
    "log", "log-append", "status", "writepid", "daemon", "cd", "chroot", "user",
    "group", "config", "auth-user-pass", "mark", "tmp-dir", "iproute", "syslog",
    "dev-node", "askpass", "echo", "setenv", "setenv-safe", "machine-readable-output",
    "verb", "mute", "auth-nocache", "ifconfig-noexec", "route-noexec",
    "tls-export-cert", "dhcp-release", "service", "pull-filter", NULL
  };
  int in = open (src, O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
  if (in < 0)
    return -1;
  struct stat st;
  if (fstat (in, &st) || !S_ISREG (st.st_mode) || st.st_size > 256 * 1024)
    {
      close (in);
      errno = EINVAL;
      return -1;
    }
  char *b = malloc (st.st_size + 1);
  ssize_t n = b ? read (in, b, st.st_size) : -1;
  close (in);
  if (n < 0)
    {
      free (b);
      return -1;
    }
  b[n] = 0;
  FILE *o = fopen (dst, "we");
  if (!o)
    {
      free (b);
      return -1;
    }
  fchmod (fileno (o), 0600);
  char block[40] = "";
  *wants_auth = 0;
  for (char *l = b, *e; l && *l; l = e)
    {
      e = strchr (l, '\n');
      if (e)
        *e++ = 0;
      size_t ll = strlen (l);
      if (ll && l[ll - 1] == '\r')
        l[--ll] = 0;
      char *s = l;
      while (*s == ' ' || *s == '\t')
        s++;
      if (block[0])
        {
          /* inline keys and certificates go as they are */
          char end[48];
          snprintf (end, sizeof end, "</%s>", block);
          if (!strncmp (s, end, strlen (end)))
            {
              if (strcmp (block, "auth-user-pass"))
                fprintf (o, "%s\n", s);
              block[0] = 0;
            }
          else if (strcmp (block, "auth-user-pass"))
            fprintf (o, "%s\n", l);
          continue;
        }
      if (*s == '<' && s[1] != '/')
        {
          char *gt = strchr (s, '>');
          if (gt && gt - s - 1 < (int) sizeof block)
            {
              snprintf (block, sizeof block, "%.*s", (int) (gt - s - 1), s + 1);
              if (!strcmp (block, "connection"))
                block[0] = 0;       /* its lines are directives: filtered */
              else if (!strcmp (block, "auth-user-pass"))
                {
                  *wants_auth = 1;
                  continue;
                }
              fprintf (o, "%s\n", s);
              continue;
            }
        }
      if (!*s || *s == '#' || *s == ';' || *s == '<')
        {
          fprintf (o, "%s\n", s);
          continue;
        }
      char word[48];
      int wl = 0;
      while (s[wl] && s[wl] != ' ' && s[wl] != '\t' && wl < 47)
        word[wl] = s[wl], wl++;
      word[wl] = 0;
      int bad = 0;
      for (int i = 0; drop[i]; i++)
        if (!strcmp (word, drop[i]))
          bad = 1;
      if (!strcmp (word, "auth-user-pass"))
        *wants_auth = 1;
      if (!bad)
        fprintf (o, "%s\n", s);
    }
  free (b);
  int bad = ferror (o);
  if (fclose (o) || bad)
    return -1;
  return 0;
}

static void
vpn_state (const char *st, const char *fmt, ...)
{
  snprintf (vpn.state, sizeof vpn.state, "%s", st);
  va_list a;
  va_start (a, fmt);
  vsnprintf (vpn.message, sizeof vpn.message, fmt, a);
  va_end (a);
}

static void
vpn_set_connected (int c)
{
  if (vpn.connected == c)
    return;
  vpn.connected = c;
  vdns.connected = c;
  if (!c)
    {
      vdns.ndns = 0;
      vpn.address[0] = 0;
    }
  write_resolv ();
  firewall_apply ();
}

static void
vpn_forget (void)
{
  char p[300];
  snprintf (p, sizeof p, "%s/auth", vpn_run);
  unlink (p);
}

static void
vpn_stop (void)
{
  if (vpn.pid > 0)
    {
      kill (vpn.pid, SIGTERM);
      for (int i = 0; i < 40; i++)
        {
          if (waitpid (vpn.pid, NULL, WNOHANG) == vpn.pid)
            {
              vpn.pid = 0;
              break;
            }
          usleep (100000);
        }
      if (vpn.pid > 0)
        {
          kill (vpn.pid, SIGKILL);
          waitpid (vpn.pid, NULL, 0);
        }
      vpn.pid = 0;
      netlog ("VPN: stopped");
    }
  vpn_forget ();
  vpn_set_connected (0);
}

static void
vpn_start (void)
{
  char prof[300], conf_p[300], auth[300], logp[300];
  int wants_auth;
  vpn.authfail = vpn.failed = 0;
  if (!vc.profile[0] || strchr (vc.profile, '/') || vc.profile[0] == '.')
    {
      vpn_state ("failed", "Choose a VPN profile (drop an .ovpn file on the window)");
      vpn.failed = 1;
      return;
    }
  if (access (ovpn_bin, X_OK))
    {
      vpn_state ("failed", "OpenVPN isn't installed (Updates installs it)");
      vpn.failed = 1;
      return;
    }
  mkdir (vpn_run, 0700);
  path (prof, sizeof prof, "vpnprofiles/");
  strncat (prof, vc.profile, sizeof prof - strlen (prof) - 1);
  snprintf (conf_p, sizeof conf_p, "%s/profile.conf", vpn_run);
  snprintf (auth, sizeof auth, "%s/auth", vpn_run);
  snprintf (logp, sizeof logp, "%s/log", vpn_run);
  if (profile_copy (prof, conf_p, &wants_auth))
    {
      vpn_state ("failed", "Can't read the profile %s: %s", vc.profile, strerror (errno));
      vpn.failed = 1;
      return;
    }
  if (wants_auth && (!vc.user[0] || !vc.password[0]))
    {
      vpn_state ("failed", "This VPN needs your service user name and password");
      vpn.failed = 1;
      return;
    }
  if (wants_auth)
    {
      int f = open (auth, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC | O_NOFOLLOW, 0600);
      if (f < 0)
        {
          vpn_state ("failed", "Can't write %s", auth);
          vpn.failed = 1;
          return;
        }
      dprintf (f, "%s\n%s\n", vc.user, vc.password);
      close (f);
    }
  char mark[16], profdir[300];
  snprintf (mark, sizeof mark, "%d", FW_MARK);
  path (profdir, sizeof profdir, "vpnprofiles");
  char *argv[32];
  int a = 0;
  argv[a++] = (char *) ovpn_bin;
  argv[a++] = "--cd"; argv[a++] = profdir;
  argv[a++] = "--config"; argv[a++] = conf_p;
  if (wants_auth)
    {
      argv[a++] = "--auth-user-pass"; argv[a++] = auth;
    }
  argv[a++] = "--script-security"; argv[a++] = "1";
  argv[a++] = "--mark"; argv[a++] = mark;
  argv[a++] = "--log"; argv[a++] = logp;
  argv[a++] = "--verb"; argv[a++] = "3";
  argv[a++] = "--auth-retry"; argv[a++] = "none";
  argv[a] = NULL;
  /* TUN is a module in a distribution's kernel (the x86-64 image's), and with no udev nothing loads it when openvpn
     opens the device */
  if (access ("/dev/net/tun", F_OK))
    {
      pid_t m = fork ();
      if (m == 0)
        {
          execl ("/usr/sbin/modprobe", "modprobe", "-q", "tun", (char *) NULL);
          _exit (127);
        }
      if (m > 0)
        waitpid (m, NULL, 0);
    }
  pid_t p = fork ();
  if (p == 0)
    {
      int nul = open ("/dev/null", O_RDWR);
      dup2 (nul, 0);
      dup2 (nul, 1);
      dup2 (nul, 2);
      setsid ();
      execv (argv[0], argv);
      _exit (127);
    }
  if (p < 0)
    {
      vpn_state ("failed", "Can't start OpenVPN: %s", strerror (errno));
      return;
    }
  vpn.pid = p;
  vpn.logpos = 0;
  vpn.started = now ();
  vpn.server[0] = 0;
  vpn_state ("connecting", "Connecting to %s...", vc.profile);
  netlog ("VPN: OpenVPN started (%s)", vc.profile);
}

/* what OpenVPN has said since last time */
static void
vpn_log (void)
{
  char p[300];
  snprintf (p, sizeof p, "%s/log", vpn_run);
  int f = open (p, O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
  if (f < 0)
    return;
  struct stat st;
  if (fstat (f, &st) || st.st_size < vpn.logpos)
    vpn.logpos = 0;
  if (st.st_size == vpn.logpos)
    {
      close (f);
      return;
    }
  static char b[16384];
  lseek (f, vpn.logpos, SEEK_SET);
  ssize_t n = read (f, b, sizeof b - 1);
  close (f);
  if (n <= 0)
    return;
  b[n] = 0;
  /* whole lines only */
  char *end = strrchr (b, '\n');
  if (!end)
    return;
  end[1] = 0;
  vpn.logpos += end + 1 - b;
  for (char *l = strtok (b, "\n"); l; l = strtok (NULL, "\n"))
    {
      char *m;
      if (strstr (l, "Initialization Sequence Completed"))
        {
          vpn_state ("connected", "Connected%s%s", vpn.server[0] ? " to " : "", vpn.server);
          netlog ("VPN: connected to %s (%s)", vpn.server, vpn.address);
          vpn_set_connected (1);
        }
      else if (strstr (l, "AUTH_FAILED"))
        {
          vpn.authfail = 1;
          vpn_state ("failed", "The VPN server refused the user name or password "
                     "(NordVPN: the service credentials, not your account's)");
        }
      else if ((m = strstr (l, "Peer Connection Initiated with ")))
        {
          m += strlen ("Peer Connection Initiated with ");
          if (!strncmp (m, "[AF_INET]", 9))
            m += 9;
          else if (!strncmp (m, "[AF_INET6]", 10))
            m += 10;
          snprintf (vpn.server, sizeof vpn.server, "%.*s", (int) strcspn (m, " \r"), m);
        }
      else if ((m = strstr (l, "PUSH: Received control message: '")))
        {
          vdns.ndns = 0;
          for (char *d = m; (d = strstr (d, "dhcp-option DNS ")); )
            {
              d += 16;
              char ip[20];
              snprintf (ip, sizeof ip, "%.*s", (int) strcspn (d, ",'"), d);
              if (vdns.ndns < 3 && !parse_ip (ip, &vdns.dns[vdns.ndns]))
                vdns.ndns++;
            }
          char *ic = strstr (m, ",ifconfig ");
          if (ic)
            {
              ic += 10;
              snprintf (vpn.address, sizeof vpn.address, "%.*s", (int) strcspn (ic, " ,'"), ic);
            }
        }
      else if (strstr (l, "Restart pause") || strstr (l, "SIGUSR1[soft") || strstr (l, "SIGHUP"))
        {
          if (vpn.connected)
            netlog ("VPN: connection lost, reconnecting");
          if (!vpn.authfail)
            vpn_state ("connecting", "Reconnecting...");
          vpn_set_connected (0);
        }
      else if ((m = strstr (l, "Options error: ")) || (m = strstr (l, "RESOLVE: Cannot resolve host address: "))
               || (m = strstr (l, "Cannot open TUN/TAP dev ")))
        {
          vpn_state (vpn.connected ? "connected" : vpn.state, "%.150s", m);
          netlog ("VPN: %s", m);
        }
    }
}

static void
vpn_tick (int have_net)
{
  static struct vpnconf last;
  if (vpn.pid > 0)
    vpn_log ();
  if (!vc.enabled)
    {
      if (vpn.pid > 0)
        vpn_stop ();
      vpn_state ("off", "%s", "");
      return;
    }
  if (memcmp (&last, &vc, sizeof vc))
    {
      /* settings changed: start again */
      last = vc;
      if (vpn.pid > 0)
        vpn_stop ();
      vpn.failed = vpn.authfail = 0;
      vpn.restart_at = 0;
    }
  if (vpn.pid > 0 || vpn.failed || vpn.authfail)
    return;
  if (!have_net)
    {
      vpn_state ("waiting", "Waiting for the network");
      return;
    }
  if (now () >= vpn.restart_at)
    vpn_start ();
}

/* OpenVPN went */
static void
vpn_exited (int ws)
{
  vpn.pid = 0;
  vpn_forget ();
  vpn_log ();
  vpn_set_connected (0);
  netlog ("VPN: OpenVPN stopped (%d)", WIFEXITED (ws) ? WEXITSTATUS (ws) : 128 + WTERMSIG (ws));
  if (vpn.authfail)
    return;
  if (WIFEXITED (ws) && WEXITSTATUS (ws) == 127)
    {
      vpn.failed = 1;
      vpn_state ("failed", "Can't run %s", ovpn_bin);
      return;
    }
  if (!strcmp (vpn.state, "connecting") && now () - vpn.started < 5 && vpn.message[0] != 'O'
      && strncmp (vpn.message, "RESOLVE", 7) && strncmp (vpn.message, "Cannot", 6))
    vpn_state ("failed", "OpenVPN stopped at once: see /run/rol-vpn/log");
  else if (strcmp (vpn.state, "failed"))
    vpn_state ("connecting", "%s", vpn.message[0] ? vpn.message : "Reconnecting...");
  /* again in 15 seconds (it may be the profile; the network may be back) */
  vpn.restart_at = now () + 15;
  if (!strcmp (vpn.state, "failed"))
    vpn.restart_at = now () + 60;
}

/* the settings changed? (each second) */
static void
fwvpn_tick (int have_net)
{
  char p[300];
  struct stat st;
  path (p, sizeof p, "firewall");
  time_t a = stat (p, &st) == 0 ? st.st_mtime : 0;
  path (p, sizeof p, "vpn");
  time_t b = stat (p, &st) == 0 ? st.st_mtime : 0;
  path (p, sizeof p, "firewall.nft");
  time_t c = stat (p, &st) == 0 ? st.st_mtime : 0;
  int apply = 0;
  if (a != fw_mtime || c != nft_mtime)
    {
      fw_mtime = a;
      nft_mtime = c;
      fw_read (&fw);
      apply = 1;
    }
  if (b != vpn_mtime)
    {
      struct vpnconf old = vc;
      vpn_mtime = b;
      vpn_read (&vc);
      if (old.enabled != vc.enabled || old.killswitch != vc.killswitch || old.lan != vc.lan)
        apply = 1;
    }
  if (apply)
    firewall_apply ();
  vpn_tick (have_net);
}

static void
wifi_stop (void)
{
  if (wpa.pid > 0)
    wpa_stop ();
}

int
main (int argc, char **argv)
{
  int opt;
  while ((opt = getopt (argc, argv, "d:w:r:n:o:R:")) != -1)
    if (opt == 'd')
      dir = optarg;
    else if (opt == 'n')
      nft_bin = optarg;
    else if (opt == 'o')
      ovpn_bin = optarg;
    else if (opt == 'R')
      vpn_run = optarg;
    else if (opt == 'w')
      wpa_bin = optarg;
    else if (opt == 'r')
      resolv = optarg;
  signal (SIGPIPE, SIG_IGN);
  mkdir (dir, 0755);
  sock = socket (AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0);
  if_up ("lo", 1);
  char all[200], wired[IFNAMSIZ], wifi[IFNAMSIZ], cfgp[300], reqp[300];
  path (cfgp, sizeof cfgp, "config");
  path (reqp, sizeof reqp, "request");
  /* the settings as they stand, for RISC OS's plug-in to start from */
  if (access (cfgp, F_OK))
    put_file ("config", "interface=auto\nmode=dhcp\nhostname=riscos\nwifi_country=GB\n");
  double last_status = 0, link_since = 0;
  int last_carrier = -1, applied = 0;
  for (;;)
    {
      /* reap wpa_supplicant if it went */
      int ws;
      pid_t w;
      while ((w = waitpid (-1, &ws, WNOHANG)) > 0)
        if (w == wpa.pid)
          {
            wpa.pid = 0;
            wpa_close_ctrl ();
            say ("wpa_supplicant stopped (%d): see /run/wpa_supplicant.log",
                 WIFEXITED (ws) ? WEXITSTATUS (ws) : 128 + WTERMSIG (ws));
            netlog ("wpa_supplicant stopped (%d)",
                    WIFEXITED (ws) ? WEXITSTATUS (ws) : 128 + WTERMSIG (ws));
          }
        else if (w == vpn.pid)
          vpn_exited (ws);
      struct stat st;
      time_t mt = stat (cfgp, &st) == 0 ? st.st_mtime : 0;
      int changed = 0;
      if (mt != conf_mtime)
        {
          conf_mtime = mt;
          config_read (&conf);
          if (sethostname (conf.hostname, strlen (conf.hostname))) { }
          changed = 1;
        }
      list_interfaces (wired, wifi, all, sizeof all, strcmp (conf.interface, "off") != 0);

      /* which interface */
      char pick[IFNAMSIZ] = "";
      int off = !strcmp (conf.interface, "off");
      int wired_carrier = wired[0] && !off
        ? (if_up (wired, 1), (int) read_num ("/sys/class/net/%s/carrier", wired)) : 0;
      if (off)
        ;
      else if (!strcmp (conf.interface, "wired"))
        snprintf (pick, sizeof pick, "%s", wired);
      else if (!strcmp (conf.interface, "wifi"))
        snprintf (pick, sizeof pick, "%s", wifi);
      else if (wired_carrier == 1 || !wifi[0] || (!conf.ssid[0] && wired[0]))
        snprintf (pick, sizeof pick, "%s", wired[0] ? wired : wifi);
      else
        snprintf (pick, sizeof pick, "%s", wifi);

      if (strcmp (pick, want_ifn) || changed)
        {
          if (strcmp (pick, want_ifn))
            {
              unconfigure ();
              dhcp_stop ();
              if (want_ifn[0] && (off || strcmp (want_ifn, wired)))
                if_up (want_ifn, 0);
            }
          snprintf (want_ifn, sizeof want_ifn, "%s", pick);
          altname_move (want_ifn);
          last_carrier = -1;
          applied = 0;
          if (changed)
            {
              unconfigure ();
              dhcp_stop ();
            }
        }
      int wireless = want_ifn[0] && is_wireless (want_ifn);
      /* Wi-Fi: wpa_supplicant runs whenever there's a wireless interface
         and the network isn't off, so a scan can be made */
      if (wifi[0] && strcmp (conf.interface, "off") && strcmp (conf.interface, "wired"))
        wpa_update (wifi, &conf);
      else
        wifi_stop ();

      if (!want_ifn[0])
        {
          strcpy (state, strcmp (conf.interface, "off") ? "nointerface" : "off");
          if (!strcmp (conf.interface, "off"))
            say ("The network is off");
          else
            say ("No %s interface", !strcmp (conf.interface, "wifi") ? "Wi-Fi"
                 : !strcmp (conf.interface, "wired") ? "wired" : "network");
        }
      else
        {
          if_up (want_ifn, 1);
          int carrier = (int) read_num ("/sys/class/net/%s/carrier", want_ifn);
          if (carrier != last_carrier)
            {
              netlog ("%s: link %s", want_ifn, carrier == 1 ? "up" : "down");
              if (wireless)
                wpa.ps_set = 0;
              if (carrier != 1)
                {
                  unconfigure ();
                  dhcp_stop ();
                  applied = 0;
                }
              else
                link_since = now ();
              last_carrier = carrier;
            }
          if (carrier != 1)
            {
              strcpy (state, wireless && conf.ssid[0] ? "associating" : "nolink");
              if (wireless && !conf.ssid[0])
                say ("Choose a Wi-Fi network");
              else if (wireless)
                say ("Joining %s...", conf.ssid);
              else
                say ("%s: no cable (no link)", want_ifn);
            }
          else
            {
              (void) link_since;
              /* Wi-Fi power saving, as the settings say (off unless
                 wifi_powersave=on), each time the link comes up: drivers
                 can set it again as they connect */
              if (wireless && wpa.pid > 0 && !wpa.ps_set)
                {
                  char r[64];
                  int on = !strcasecmp (conf.powersave, "on");
                  if (!wpa_cmd (on ? "SET ps 1" : "SET ps 0", r, sizeof r))
                    netlog ("%s: power saving %s (%s)", want_ifn, on ? "on" : "off",
                            strncmp (r, "OK", 2) ? "not done" : "done");
                  wpa.ps_set = 1;
                }
              if (!applied)
                {
                  if (!strcmp (conf.mode, "manual"))
                    apply_manual (want_ifn);
                  else
                    dhcp_start (want_ifn);
                  applied = 1;
                }
              strcpy (state, cur.ip ? "configured" : "dhcp");
            }
        }

      /* requests from RISC OS */
      char req[64];
      if (read_small (reqp, req, sizeof req) >= 0)
        {
          unlink (reqp);
          if (!strncmp (req, "scan", 4))
            {
              char r[64];
              if (wpa.pid > 0 && !wpa_cmd ("SCAN", r, sizeof r))
                {
                  wpa.scanning = 1;
                  wpa.scan_asked = now ();
                  say ("Looking for Wi-Fi networks...");
                }
              else
                put_file ("scan", wifi[0] ? "# Wi-Fi isn't ready (try again)\n"
                                          : "# No Wi-Fi interface\n");
            }
          else if (!strncmp (req, "fwdump", 6))
            {
              /* the rules as the kernel has them, for a look */
              static char out[16384];
              char *argv[] = { (char *) nft_bin, "list", "ruleset", NULL };
              if (run (argv, out, sizeof out) < 0)
                snprintf (out, sizeof out, "# can't run %s\n", nft_bin);
              /* tabs as two spaces (Edit shows a tab as [09]) */
              static char t[24576];
              size_t j = 0;
              for (const char *c = out; *c && j < sizeof t - 3; c++)
                if (*c == '\t')
                  t[j++] = ' ', t[j++] = ' ';
                else
                  t[j++] = *c;
              t[j] = 0;
              put_file ("fwrules", t);
            }
          last_status = 0;
        }
      if (wpa.scanning && now () - wpa.scan_asked > 4)
        {
          wpa.scanning = 0;
          wpa_scan_results ();
        }

      if (dh.state != D_IDLE)
        dhcp_tick (conf.hostname);
      fwvpn_tick (cur.ip != 0);
      if (now () - last_status >= 2)
        {
          vpnstatus_write ();
          fwstatus_write ();
          altname_move (want_ifn);   /* (an adapter unplugged and back keeps it) */
          status_write (all, !want_ifn[0] ? "" : wireless ? "wifi" : "wired");
          last_status = now ();
        }
      /* wait for DHCP or a second */
      struct pollfd p = { dh.fd, POLLIN, 0 };
      if (dh.fd >= 0 && poll (&p, 1, 500) > 0)
        dhcp_input (conf.hostname);
      else if (dh.fd < 0)
        usleep (500000);
    }
}
