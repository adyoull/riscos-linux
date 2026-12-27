/* NativeSupport: the programs started at &8000, and NativeSupport$LeaveApps.
   Part of native.c (included there, before sync.c; not compiled on its own).

   (0.56) A program's image is patched when it starts (its synchronisation
   at &8000: sync.c), and the patching can't tell an instruction from data
   with the same bits. RPCEmu carries its emulated machine's modules as
   bytes in its !RunImage; three words of its EtherRPCEm were made UDFs and
   the emulated machine stopped at DHCP. NativeSupport$LeaveApps names
   programs whose image is left as it is, as NativeSupport$Leave does for
   modules: their privileged instructions still work, through the
   processor's traps (slower).

   How a program is known: by the command that started it. FileSwitch
   copies that command to the environment string (OS_GetEnv) before it
   loads the file and synchronises it (StartUpTheApplication, then
   int_DoLoadFile), so at the synchronisation OS_GetEnv's first word is the
   program's file name as it was run: "ADFS::HardDisc4.$.Apps.!RPCEmu.
   !RunImage", or "<Obey$Dir>.!RunImage" from an Obey file (expanded here
   with OS_GSTrans). Wimp_StartTask and *Run both get there; so do
   UnixLib's child programs. A name in the list matches, without regard to
   case and with or without a leading "!":
   - the file's leaf name ("!RunImage" would match every such program);
   - the directory holding it ("bin" in "!Foo.bin.foo");
   - the nearest application directory around it (the closest one whose
     name starts with "!": "!RPCEmu" for "...!RPCEmu.!RunImage");
   - or, for a name with "." or ":" in it, the end of the file name from a
     "." or ":" ("!RPCEmu.!RunImage", "Apps.Emulation.!RPCEmu.!RunImage").
   Empty names (",,", a leading or trailing comma) are ignored, as are
   spaces around names. Unset, nothing is left and nothing else changes
   (the programs are still noted here, for *NativeSupport).

   The last PROGS_MAX programs are kept, with their words patched or that
   they were left: *NativeSupport and *NativeSupport Programs show them;
   with NativeSupport$Debug each start is logged (ns-prog ...), and a
   program left is always logged. A later synchronisation of part of a
   program's own image (sync.c 'o') follows the decision made at its start,
   found by the same command (kept as it was, before OS_GSTrans: the
   expansion of <Obey$Dir> can change after the start).

   (0.57) ELF programs (*SOMRun: SOManager and ld-riscos) are known the
   same way, at their first SWI (sync.c, elf_start): SOMRun starts them with
   OS_FSControl 2, which sets the environment string to the ELF file's name
   as it was run, and nothing synchronises their image. They are shown with
   "(ELF)" after the name. */

#define PROGS_MAX	16
#define PROG_CMD	96	/* the command's first word as kept */
#define PROG_NAME	32	/* the name shown */

static struct prog
{
  char cmd[PROG_CMD];		/* OS_GetEnv's first word, as it was */
  char name[PROG_NAME];		/* application directory, else leaf */
  unsigned char when[5];	/* OS_GetEnv's start time: one start's
				   synchronisations (FileSwitch makes two,
				   before and after Service_UKCompression)
				   are one start */
  unsigned starts, words, left, own, logged;
  unsigned char elf;		/* (0.57) an ELF program (sync.c, elf_start) */
  unsigned char elf_done;	/* its image patched (or left) this start */
} progs[PROGS_MAX];
static unsigned nprogs, progs_next, progs_left;

static char leaveapps[1024];	/* NativeSupport$LeaveApps (read each start) */
static char prog_path[256];	/* the program's file name, expanded */

/* OS_GetEnv's first word into cmd (size n), and the time it started
   into when (5 bytes) if it's given: 0 if there's no command */
static int
prog_command (char *cmd, unsigned n, unsigned char *when)
{
  unsigned vcpu = get_tls ();
  unsigned saved = *(volatile unsigned *) (vcpu + 24);
  regs e = {{ 0 }};
  int bad = swix_regs (0x10, &e) != 0;		/* OS_GetEnv */
  *(volatile unsigned *) (vcpu + 24) = saved;
  if (bad || e.r[0] < 0x8000u)
    return 0;
  const char *c = (const char *) e.r[0];
  if (when)
    for (int j = 0; j < 5; j++)
      when[j] = e.r[2] >= 0x8000u ? ((const unsigned char *) e.r[2])[j] : 0;
  unsigned k = 0;
  while (k + 1 < n && (unsigned char) c[k] > ' ')
    {
      cmd[k] = c[k];
      k++;
    }
  cmd[k] = 0;
  return k != 0;
}

/* cmd expanded (OS_GSTrans: "<Obey$Dir>.!RunImage") into prog_path */
static void
prog_expand (const char *cmd)
{
  unsigned k = 0, angle = 0;
  for (const char *p = cmd; *p; p++)
    angle |= *p == '<';
  if (angle)
    {
      unsigned vcpu = get_tls ();
      unsigned saved = *(volatile unsigned *) (vcpu + 24);
      regs g = {{ (unsigned) cmd, (unsigned) prog_path, sizeof prog_path - 1 }};
      int bad = swix_regs (0x27, &g) != 0;	/* OS_GSTrans */
      *(volatile unsigned *) (vcpu + 24) = saved;
      if (!bad && g.r[2] < sizeof prog_path)
	{
	  prog_path[g.r[2]] = 0;
	  return;
	}
    }
  while (cmd[k] && k + 1 < sizeof prog_path)
    {
      prog_path[k] = cmd[k];
      k++;
    }
  prog_path[k] = 0;
}

/* a[0..na) and b[0..nb) the same, case aside, a leading '!' on either
   ignored */
static int
name_eq (const char *a, int na, const char *b, int nb)
{
  if (na && *a == '!')
    a++, na--;
  if (nb && *b == '!')
    b++, nb--;
  if (na != nb || !na)
    return 0;
  for (int i = 0; i < na; i++)
    {
      char x = a[i], y = b[i];
      if (x >= 'A' && x <= 'Z')
	x += 32;
      if (y >= 'A' && y <= 'Z')
	y += 32;
      if (x != y)
	return 0;
    }
  return 1;
}

/* where in prog_path its leaf, the directory holding it and the nearest
   application directory start, and how long each is (0: none) */
struct pathparts { const char *leaf, *dir, *app; int nleaf, ndir, napp; };

static void
path_parts (struct pathparts *pp)
{
  const char *s = prog_path;
  int n = 0, starts[64], ends[64], k = 0;
  while (s[n])
    n++;
  /* the components, split at '.' and ':' */
  int b = 0;
  for (int i = 0; i <= n && k < 64; i++)
    if (i == n || s[i] == '.' || s[i] == ':')
      {
	if (i > b)
	  starts[k] = b, ends[k] = i, k++;
	b = i + 1;
      }
  pp->leaf = pp->dir = pp->app = s;
  pp->nleaf = pp->ndir = pp->napp = 0;
  if (!k)
    return;
  pp->leaf = s + starts[k - 1], pp->nleaf = ends[k - 1] - starts[k - 1];
  if (k >= 2)
    pp->dir = s + starts[k - 2], pp->ndir = ends[k - 2] - starts[k - 2];
  for (int j = k - 2; j >= 0; j--)
    if (s[starts[j]] == '!')
      {
	pp->app = s + starts[j], pp->napp = ends[j] - starts[j];
	break;
      }
}

/* the name in list entry e[0..ne) matches prog_path */
static int
entry_matches (const char *e, int ne, const struct pathparts *pp)
{
  int dotted = 0;
  for (int i = 0; i < ne; i++)
    dotted |= e[i] == '.' || e[i] == ':';
  if (!dotted)
    return name_eq (e, ne, pp->leaf, pp->nleaf)
      || name_eq (e, ne, pp->dir, pp->ndir)
      || name_eq (e, ne, pp->app, pp->napp);
  int n = 0;
  while (prog_path[n])
    n++;
  if (ne > n)
    return 0;
  const char *t = prog_path + n - ne;
  if (t > prog_path && t[-1] != '.' && t[-1] != ':')
    return 0;
  for (int i = 0; i < ne; i++)
    {
      char x = e[i], y = t[i];
      if (x >= 'A' && x <= 'Z')
	x += 32;
      if (y >= 'A' && y <= 'Z')
	y += 32;
      if (x != y)
	return 0;
    }
  return 1;
}

/* prog_path is named in NativeSupport$LeaveApps */
static int
leave_app (const struct pathparts *pp)
{
  unsigned vcpu = get_tls ();
  unsigned saved = *(volatile unsigned *) (vcpu + 24);
  regs v = {{ (unsigned) "NativeSupport$LeaveApps", (unsigned) leaveapps, sizeof leaveapps - 1, 0, 0 }};
  int have = !swix_regs (OS_ReadVarVal, &v) && v.r[2] && v.r[2] < sizeof leaveapps;
  *(volatile unsigned *) (vcpu + 24) = saved;
  if (!have)
    return 0;
  leaveapps[v.r[2]] = 0;
  for (const char *p = leaveapps; *p;)
    {
      while (*p == ' ')
	p++;
      int n = 0;
      while (p[n] && p[n] != ',')
	n++;
      int m = n;
      while (m && (unsigned char) p[m - 1] <= ' ')
	m--;
      if (m && entry_matches (p, m, pp))
	return 1;
      p += n;
      if (*p == ',')
	p++;
    }
  return 0;
}

static int
str_same (const char *a, const char *b)
{
  while (*a && *a == *b)
    a++, b++;
  return *a == *b;
}

/* the entry for cmd, or -1 */
static int
prog_find (const char *cmd)
{
  for (unsigned i = 0; i < nprogs; i++)
    if (str_same (progs[i].cmd, cmd))
      return (int) i;
  return -1;
}

/* "ns-prog patched 29 !RPCEmu ADFS::...!RunImage" on Linux's stderr */
static void
prog_log (const struct prog *p, unsigned words)
{
  char buf[64 + PROG_NAME + sizeof prog_path];
  int n = 0;
  const char *h = p->left ? "ns-prog left (NativeSupport$LeaveApps) " : "ns-prog patched ";
  while (*h)
    buf[n++] = *h++;
  if (!p->left)
    {
      char d[12];
      int k = 0;
      unsigned v = words;
      do
	d[k++] = (char) ('0' + v % 10), v /= 10;
      while (v);
      while (k)
	buf[n++] = d[--k];
      buf[n++] = ' ';
    }
  for (const char *s = p->name; *s; s++)
    buf[n++] = *s;
  buf[n++] = ' ';
  for (const char *s = prog_path; *s && n < (int) sizeof buf - 1; s++)
    buf[n++] = *s;
  buf[n++] = '\n';
  lsys3 (4, 2, (unsigned) buf, n);
}

/* A program starting (its image synchronised at &8000): its entry, made
   or found, with left set if it's to be left. NULL if OS_GetEnv has no
   command (nothing is left then). */
static struct prog *
prog_start (void)
{
  char cmd[PROG_CMD];
  unsigned char when[5];
  if (!prog_command (cmd, sizeof cmd, when))
    return NULL;
  prog_expand (cmd);
  struct pathparts pp;
  path_parts (&pp);
  int left = leave_app (&pp);
  int i = prog_find (cmd);
  struct prog *p;
  if (i < 0)
    {
      if (nprogs < PROGS_MAX)
	i = (int) nprogs++;
      else
	i = (int) progs_next, progs_next = (progs_next + 1) % PROGS_MAX;
      p = &progs[i];
      unsigned k = 0;
      while (cmd[k])
	p->cmd[k] = cmd[k], k++;
      p->cmd[k] = 0;
      const char *nm = pp.napp ? pp.app : pp.leaf;
      int nn = pp.napp ? pp.napp : pp.nleaf;
      if (nn > PROG_NAME - 1)
	nn = PROG_NAME - 1;
      for (k = 0; k < (unsigned) nn; k++)
	p->name[k] = nm[k];
      p->name[k] = 0;
      p->starts = p->words = p->own = p->logged = 0;
      p->elf = p->elf_done = 0;
    }
  p = &progs[i];
  int same = p->starts != 0;
  for (int j = 0; j < 5; j++)
    same &= p->when[j] == when[j];
  if (!same)
    {
      /* a new start (not this start's second synchronisation) */
      p->starts++;
      p->words = 0;		/* (this start's) */
      p->logged = 0;
      p->elf_done = 0;
      for (int j = 0; j < 5; j++)
	p->when[j] = when[j];
      if (left)
	progs_left++;
    }
  p->left = left;
  return p;
}

/* After the start's patching (or its leaving): logged */
static void
prog_done (struct prog *p, unsigned words)
{
  if (!p)
    return;
  p->words += words;
  if ((p->left || debug_faults) && (!p->logged || words))
    {
      prog_log (p, words);
      p->logged = 1;
    }
}

/* A synchronisation of part of the running program's own image: whether
   it was left at its start (then this is left too) */
static struct prog *
prog_current (void)
{
  char cmd[PROG_CMD];
  if (!nprogs || !prog_command (cmd, sizeof cmd, NULL))
    return NULL;
  int i = prog_find (cmd);
  return i < 0 ? NULL : &progs[i];
}

static void line_out (const char *label, unsigned v);

/* *NativeSupport's lines for them (and *NativeSupport Programs) */
static void
progs_out (void)
{
  line_out ("Programs left unpatched (NativeSupport$LeaveApps): ", progs_left);
  write0 ("Programs started (the last ");
  write_dec (PROGS_MAX);
  write0 ("; NativeSupport$LeaveApps leaves a program's image unpatched):");
  newline ();
  if (!nprogs)
    {
      write0 ("  none yet");
      newline ();
    }
  for (unsigned j = 0; j < nprogs; j++)
    {
      /* oldest first */
      unsigned i = nprogs < PROGS_MAX ? j : (progs_next + j) % PROGS_MAX;
      struct prog *p = &progs[i];
      write0 ("  ");
      write0 (p->name);
      if (p->elf)
	write0 (" (ELF)");
      write0 (": ");
      if (p->left)
	write0 ("left unpatched (NativeSupport$LeaveApps)");
      else
	{
	  write_dec (p->words);
	  write0 (" words patched");
	}
      write0 (", started ");
      write_dec (p->starts);
      write0 (p->starts == 1 ? " time (" : " times (");
      write0 (p->cmd);
      write0 (")");
      newline ();
    }
}
