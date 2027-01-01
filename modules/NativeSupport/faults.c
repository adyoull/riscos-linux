/* NativeSupport: faults: the IOC timer, the lite PMP's abort handlers, DFAR and DFSR.
   Part of native.c (included there; not compiled on its own). */
/* ------------------------------------------------------------------------
   Faults: the IOC timer, the lite PMP's abort handlers, DFAR and DFSR */
static unsigned dab_claimed;	/* (0.60) the data abort vector claimed */
static int
emulate_ioc_r (unsigned *R, unsigned addr, int banked)
{
  static unsigned latched;
  if (addr < 0x03200000u || addr >= 0x03201000u || (R[16] & CPSR_T)
      || addr == R[15])
    return 0;
  unsigned insn = *(volatile unsigned *) R[15];
  if ((insn & 0x0f200000u) != 0x05000000u || (insn >> 28) != 0xe)
    return 0;
  unsigned rd = (insn >> 12) & 15, rn = (insn >> 16) & 15, off = insn & 0xfff;
  unsigned a = R[rn] + ((insn & (1u << 23)) ? off : -off);
  if (rd == 15 || rn == 15 || a != addr || (banked && (rd >= 13 || rn >= 13)))
    return 0;
  unsigned reg = a & 0xff;
  if (!(insn & (1u << 20)))
    {
      if (reg == 0x4c)
	{
	  unsigned ts[2];
	  lsys3 (SYS_clock_gettime, 1, (unsigned) ts, 0);
	  /* counting down at 2 MHz from 19999 (100 Hz): a whole number of
	     periods each second, so only the nanoseconds matter */
	  latched = 19999 - ts[1] / 500 % 20000;
	}
    }
  else
    R[rd] = reg == 0x40 ? (latched & 0xff) : reg == 0x44 ? (latched >> 8) & 0xff : 0;
  R[15] += 4;
  ns.ioc++;
  return 1;
}

static int
emulate_ioc (unsigned *R, unsigned addr)
{
  return emulate_ioc_r (R, addr, 0);
}

/* (0.60) From the data abort vector (header.s, ns_dab_vector), when the
   abort has come down the chain to NativeSupport: in ABT mode, lr = the
   aborting instruction + 8, r0-r12 the aborted code's (r13 and r14 are
   ABT's own, so an access through them isn't taken). 1 if it was IOC's
   timer: done, and lr set for the return to the next instruction. */
static int
ioc_from_vector (unsigned *R)
{
  unsigned T[17];
  for (int i = 0; i < 17; i++)
    T[i] = R[i];
  T[15] = R[14] - 8;
  T[16] = R[16] & ~CPSR_T;
  if (!emulate_ioc_r (T, ns.last_dfar, 1))
    return 0;
  for (int i = 0; i < 13; i++)
    R[i] = T[i];
  R[14] -= 4;
  return 1;
}

/* With faults reported: the registers, the code around the return address
   (and the faulting pc, if it can be read) and the top of the stack, so a
   fault can be traced to the code that caused it. Reads go through
   probe_call: a word that isn't there ends that line. */
struct dumpargs { const char *what; unsigned addr, words; };
static int
p_dump (void *a)
{
  struct dumpargs *d = a;
  for (unsigned i = 0; i < d->words; i += 2)
    {
      unsigned w0 = *(volatile unsigned *) (d->addr + 4 * i);
      unsigned w1 = *(volatile unsigned *) (d->addr + 4 * i + 4);
      dbg (d->what, d->addr + 4 * i, w0, w1);
    }
  return 1;
}

/* With faults reported: where each module is (base, length, name), to
   place the addresses in the dumps. Logged when NativeSupport starts and
   as each module starts (Service_ModulePreInit): never from a fault,
   when RISC OS may be in no state to be called. */
static void
log_module (unsigned base, unsigned len, unsigned vsites)
{
      char buf[96];
      int k = 0;
      const char *h = "module";
      while (*h)
	buf[k++] = *h++;
      unsigned v[2] = { base, len };
      for (int j = 0; j < 2; j++)
	{
	  buf[k++] = ' ';
	  for (int i = 28; i >= 0; i -= 4)
	    buf[k++] = "0123456789abcdef"[(v[j] >> i) & 15];
	}
      buf[k++] = ' ';
      unsigned t = *(volatile unsigned *) (base + 16);	/* title offset */
      const char *name = t && t < len ? (const char *) (base + t) : "?";
      for (int i = 0; i < 40 && name[i] >= ' '; i++)
	buf[k++] = name[i];
      if (vsites)
	{
	  const char *v = " veneer-psr ";
	  while (*v)
	    buf[k++] = *v++;
	  char d[12];
	  int m = 0;
	  do
	    d[m++] = '0' + vsites % 10;
	  while ((vsites /= 10) && m < 11);
	  while (m)
	    buf[k++] = d[--m];
	}
      buf[k++] = '\n';
      lsys3 (4, 2, (unsigned) buf, k);
}

static void
log_modules (void)
{
  regs r = {{ 12, 0, 0 }};
  for (int n = 0; n < 400; n++)
    {
      r.r[0] = 12;
      if (swix_regs (OS_Module, &r))
	break;
      unsigned base = r.r[3];
      if (base < 0x20C00000u)
	continue;			/* the ROM's own: not wanted */
      log_module (base, *(volatile unsigned *) (base - 4) - 4, 0);
    }
}

/* Whether [lo, lo + n words) is clear of the faulting address's page and
   those next to it: reading the page that faulted (a stack about to be
   grown, say) from inside the handler upsets what handles it next. */
static int
clear_of (unsigned lo, unsigned words, unsigned addr)
{
  unsigned hi = lo + 4 * words;
  unsigned a = addr & ~0xfffu;
  /* nothing to read below &8000 or at the top of the address space (a
     return address of &10 made "lr - 32" wrap round to &FFFFFFF0; that
     read faulted inside the fault handler, and Linux ended RISC OS) */
  if (lo < 0x8000u || hi < lo || hi > 0xfffff000u)
    return 0;
  return !addr || hi <= a - 0x1000 || lo >= a + 0x2000;
}

static void
fault_dump (unsigned *R, unsigned addr)
{

  dbg ("fault-r0-2", R[0], R[1], R[2]);
  dbg ("fault-r3-5", R[3], R[4], R[5]);
  dbg ("fault-r6-8", R[6], R[7], R[8]);
  dbg ("fault-r9-11", R[9], R[10], R[11]);
  dbg ("fault-r12-cpsr", R[12], R[16], 0);
  /* The port's handlers don't have SA_NODEFER: SIGSEGV is blocked in this
     one, and a fault in a read here would end RISC OS instead of failing
     the probe. Let SIGSEGV and SIGBUS in while dumping. */
  unsigned set[2] = { 1u << (SIGSEGV_ - 1) | 1u << (SIGBUS_ - 1), 0 }, old[2];
  int masked = lsys (SYS_rt_sigprocmask, 1, (unsigned) set, (unsigned) old, 8, 0, 0) == 0;
  struct dumpargs d = { "fault-code-lr", (R[14] & ~3u) - 32, 16 };
  if (clear_of (d.addr, d.words, addr))
    probe_call (p_dump, &d);
  d = (struct dumpargs) { "fault-code-pc", (R[15] & ~3u) - 32, 16 };
  if (clear_of (d.addr, d.words, addr))
    probe_call (p_dump, &d);
  d = (struct dumpargs) { "fault-stack", R[13] & ~3u, 24 };
  if (clear_of (d.addr, d.words, addr))
    probe_call (p_dump, &d);
  if (masked)
    lsys (SYS_rt_sigprocmask, 2, (unsigned) old, 0, 8, 0, 0);
}

/* (0.61) Page tables, phase 2 (5.31-64 with /riscos/page-tables): the
   kernel enforces a page's access bits through mprotect, for user mode,
   as Linux runs all of RISC OS in user mode. A privileged access the
   bits allow (ADFFS's JIT writing a page it made user read-only, in ABT
   mode; the kernel's SWIs writing into a program's pages) faults all
   the same: it is done here, as the processor would, the page opened
   for just that access and its protection put back. The tables are
   read as the kernel keeps them (OS_ReadSysInfo 6 items 13, 14). */
static unsigned *pe_l1, *pe_l2;	/* (as last applied: see pe_init) */
static unsigned pe_lo, pe_n;	/* what's open now */
static unsigned pe_bad;		/* the page that stopped an access over two */

static void
pe_init (void)
{
  regs r = {{ 6, 0, 13 }};
  if (swix_regs (0x58, &r) || !r.r[2])
    return;
  unsigned l1 = r.r[2];
  r = (regs) {{ 6, 0, 14 }};
  if (swix_regs (0x58, &r) || !r.r[2])
    return;
  /* what the kernel last applied (its shadows, c.LinuxC pt_build: after
     the 16KB L1 and 4MB L2 come 16KB of L1 and application space's L2),
     as a processor goes by its TLB until that is flushed: an entry
     edited and not flushed yet must not decide how a page is left */
  if (r.r[2] != l1 + 0x4000)
    return;
  pe_l1 = (unsigned *) (r.r[2] + 0x400000);
  pe_l2 = pe_l1 + 0x1000;
}

/* the entry's AP[2:0] (APX in bit 2), or ~0 if the page isn't mapped */
static unsigned
pe_ap (unsigned a)
{
  /* (below &8000 the kernel keeps entries but doesn't apply them) */
  if (a - 0x8000u >= 0x20000000u - 0x8000u || (pe_l1[a >> 20] & 3) != 1)
    return ~0u;
  unsigned e = pe_l2[a >> 12];
  if (!(e & 2))
    return ~0u;
  return ((e >> 4) & 3) | ((e >> 7) & 4);
}

/* user mode's protection, as the kernel gives it (c.LinuxC pt_prot) */
static unsigned
pe_uprot (unsigned ap)
{
  return ap == 3 ? 7 : (ap == 2 || ap == 6 || ap == 7) ? 5 : 0;
}

/* open [a, a + n) for a privileged access (wr: a write), or 0 */
static int
pe_open (unsigned a, unsigned n, int wr)
{
  unsigned lo = a & ~0xfffu, hi = (a + n - 1) & ~0xfffu;
  if (a + n - 1 < a)
    return 0;
  for (unsigned p = lo;; p += 0x1000)
    {
      unsigned ap = pe_ap (p);
      if (ap == ~0u || !(ap & 3) || (wr && (ap & 4)))
	{
	  if (p != lo)
	    pe_bad = p;
	  return 0;
	}
      if (p == hi)
	break;
    }
  pe_lo = a;
  pe_n = n;
  return lsys3 (SYS_mprotect, lo, hi - lo + 0x1000, 7) == 0;
}

static void
pe_close (unsigned a, unsigned n)
{
  unsigned lo = a & ~0xfffu, hi = (a + n - 1) & ~0xfffu;
  pe_n = 0;
  for (unsigned p = lo;; p += 0x1000)
    {
      lsys3 (SYS_mprotect, p, 0x1000,
	     pe_uprot (pe_ap (p)) & ((pe_l2[p >> 12] & 1) ? ~4u : ~0u));	/* (XN) */
      if (p == hi)
	break;
    }
}

static unsigned
pe_reg (const unsigned *R, unsigned n)
{
  return n == 15 ? R[15] + 8 : R[n];
}

static unsigned
pe_shift (const unsigned *R, unsigned insn)
{
  unsigned v = pe_reg (R, insn & 15), amt = (insn >> 7) & 31;
  switch ((insn >> 5) & 3)
    {
    case 0: return v << amt;
    case 1: return amt ? v >> amt : 0;
    case 2: return amt ? (unsigned) ((int) v >> amt) : (unsigned) ((int) v >> 31);
    default:
      return amt ? (v >> amt) | (v << (32 - amt))
		 : (v >> 1) | ((R[16] & 0x20000000u) << 2);
    }
}

static unsigned
pe_ld (unsigned a, unsigned size, int sign)
{
  const volatile unsigned char *p = (const volatile unsigned char *) a;
  if (size == 1)
    return sign ? (unsigned) (int) (signed char) p[0] : p[0];
  if (size == 2)
    {
      unsigned v = p[0] | p[1] << 8;
      return sign ? (unsigned) (int) (short) v : v;
    }
  return p[0] | p[1] << 8 | p[2] << 16 | (unsigned) p[3] << 24;
}

static void
pe_st (unsigned a, unsigned size, unsigned v)
{
  volatile unsigned char *p = (volatile unsigned char *) a;
  if (size == 4 && !(a & 3))
    {
      *(volatile unsigned *) a = v;	/* whole, for other processes */
      return;
    }
  p[0] = v;
  if (size > 1)
    p[1] = v >> 8;
  if (size > 2)
    {
      p[2] = v >> 16;
      p[3] = v >> 24;
    }
}

static void
pe_setpc (unsigned *R, unsigned v)
{
  if (v & 1)
    R[16] |= CPSR_T;
  R[15] = v & ~1u;
}

static int
priv_ldst_1 (unsigned *R, unsigned addr)
{
  if (!pe_l2 || addr == R[15] || (R[16] & CPSR_T) || addr >= 0x20000000u)
    return 0;
  unsigned v = get_tls ();
  if (!v || (*(volatile uint8_t *) (v + VCPU_CPSR) & 0x1f) == 0x10)
    return 0;
  if (pe_ap (addr) == ~0u)
    return 0;
  unsigned insn = *(volatile unsigned *) R[15];
  unsigned rn = (insn >> 16) & 15, rd = (insn >> 12) & 15;
  int L = (insn >> 20) & 1, P = (insn >> 24) & 1, U = (insn >> 23) & 1, W = (insn >> 21) & 1;
  /* condition 15 is another set of instructions (NEON's VLD1 and VST1
     would read as STR); LDRT, STRT and their halfword forms (P clear, W
     set) are user mode's accesses: the fault is right */
  if ((insn >> 28) == 15 || (!P && W && (insn & 0x0e000000u) != 0x08000000u
			     && (insn & 0x0fb00ff0u) != 0x01000090u))
    return 0;
  if ((insn & 0x0fb00ff0u) == 0x01000090u)	/* SWP{B} */
    {
      unsigned size = (insn & (1u << 22)) ? 1 : 4, a = R[rn];
      if (!pe_open (a, size, 1))
	return 0;
      unsigned t = pe_ld (a, size, 0);
      pe_st (a, size, pe_reg (R, insn & 15));
      pe_close (a, size);
      R[rd] = t;
      R[15] += 4;
    }
  else if ((insn & 0x0c000000u) == 0x04000000u)	/* LDR/STR{B} */
    {
      if ((insn & (1u << 25)) && (insn & 0x10u))
	return 0;
      unsigned off = (insn & (1u << 25)) ? pe_shift (R, insn) : insn & 0xfffu;
      unsigned size = (insn & (1u << 22)) ? 1 : 4, base = pe_reg (R, rn);
      unsigned moved = U ? base + off : base - off, a = P ? moved : base;
      if (!pe_open (a, size, !L))
	return 0;
      unsigned t = L ? pe_ld (a, size, 0) : 0;
      if (!L)
	pe_st (a, size, pe_reg (R, rd));
      pe_close (a, size);
      if ((!P || W) && rn != 15)
	R[rn] = moved;
      R[15] += 4;
      if (L)
	{
	  if (rd == 15)
	    pe_setpc (R, t);
	  else
	    R[rd] = t;
	}
    }
  else if ((insn & 0x0e000090u) == 0x00000090u && (insn & 0x60u))	/* LDRH etc. */
    {
      unsigned sh = (insn >> 5) & 3;
      unsigned off = (insn & (1u << 22)) ? ((insn >> 4) & 0xf0u) | (insn & 15) : pe_reg (R, insn & 15);
      unsigned base = pe_reg (R, rn), moved = U ? base + off : base - off, a = P ? moved : base;
      int dbl = !L && sh >= 2, wr = !L && sh != 2;
      unsigned size = dbl ? 8 : sh == 2 ? 1 : 2;
      if (rd == 15 || (dbl && (rd & 1)) || !pe_open (a, size, wr))
	return 0;
      unsigned t0 = 0, t1 = 0;
      if (L)
	t0 = pe_ld (a, size, sh != 1);
      else if (sh == 1)
	pe_st (a, 2, pe_reg (R, rd));
      else if (sh == 2)
	{
	  t0 = pe_ld (a, 4, 0);
	  t1 = pe_ld (a + 4, 4, 0);
	}
      else
	{
	  pe_st (a, 4, pe_reg (R, rd));
	  pe_st (a + 4, 4, pe_reg (R, rd + 1));
	}
      pe_close (a, size);
      if ((!P || W) && rn != 15)
	R[rn] = moved;
      R[15] += 4;
      if (L)
	R[rd] = t0;
      else if (sh == 2)
	{
	  R[rd] = t0;
	  R[rd + 1] = t1;
	}
    }
  else if ((insn & 0x0e000000u) == 0x08000000u && !(insn & (1u << 22)))	/* LDM/STM */
    {
      unsigned list = insn & 0xffffu, n = 0;
      for (unsigned b = list; b; b &= b - 1)
	n++;
      if (!n || rn == 15)
	return 0;
      unsigned base = R[rn];
      unsigned a = U ? base + (P ? 4 : 0) : base - 4 * n + (P ? 0 : 4);
      if (!pe_open (a, 4 * n, !L))
	return 0;
      unsigned t[16], p = a;
      for (unsigned r = 0; r < 16; r++)
	if (list & (1u << r))
	  {
	    if (L)
	      t[r] = pe_ld (p, 4, 0);
	    else
	      pe_st (p, 4, pe_reg (R, r));
	    p += 4;
	  }
      pe_close (a, 4 * n);
      if (W)
	R[rn] = U ? base + 4 * n : base - 4 * n;
      R[15] += 4;
      if (L)
	for (unsigned r = 0; r < 16; r++)
	  if (list & (1u << r))
	    {
	      if (r == 15)
		pe_setpc (R, t[r]);
	      else
		R[r] = t[r];
	    }
    }
  else
    return 0;
  ns.priv_ldst++;
  return 1;
}


struct peargs { unsigned *R, addr; };
static int p_ldst (void *a) { struct peargs *p = a; return priv_ldst_1 (p->R, p->addr); }

/* the faulting instruction, done here: 1 if it was. Under a probe: the
   page may be past the end of its file, say (SIGBUS); then the page is
   closed and the fault goes on to RISC OS */
static int
priv_ldst (unsigned *R, unsigned addr)
{
  if (!pe_l2 || pe_ap (addr) == ~0u)
    return 0;
  unsigned old[2];
  int masked = traps_in (old);
  struct peargs a = { R, addr };
  int ok = probe_call (p_ldst, &a);
  if (pe_n)
    pe_close (pe_lo, pe_n);
  traps_back (masked, old);
  return ok;
}

static void
fault_body (int sig, void *si, void *uc)
{
  unsigned *R = UC_REGS (uc);
  unsigned addr = SI_ADDR (si);
  int code = SI_CODE (si);
  if (probe_sp && R[15] >= self_lo && R[15] < self_hi)
    {
      /* one of ours to a page only privileged code may use (a
	 synchronisation patching a page a program protected), and not from
	 priv_ldst itself: done, or the rest of the range went unpatched */
      if (sig == SIGSEGV_ && code == 2 && !pe_n && priv_ldst (R, addr))
	return;
      /* in an emulation (probe_call): it fails */
      R[15] = (unsigned) probe_recover;
      R[16] &= ~CPSR_T;
      ns.probe_faults++;
      pfault_addr = addr;
      pfault_code = code;
      pfault_sig = sig;
      return;
    }
  if (!dab_claimed && emulate_ioc (R, addr))
    return;
  pe_bad = 0;
  if (sig == SIGSEGV_ && code == 2 && priv_ldst (R, addr))
    return;
  if (pe_bad)				/* the first page was all right: the */
    SI_ADDR (si) = addr = pe_bad;	/* abort is the second one's */
  /* The port's mode switches all end: strb r1, [r0, #13] (the new mode
     byte); ...; tst r1, #&220; strne r0, [r0, -r0] (T or E: stop); msr
     CPSR_fs, r3; ldmdb r2, {r0-r3, ip, pc}. A return to Thumb code (an
     interrupt or callback in Iris's JavaScript) arrives with T in the PSR,
     from more routes than one; the last load interworks, so instead of
     stopping: T out of r1 and the mode byte, bit 0 into the pc it loads. */
  if (R[15] == SETCPSR_TCHECK && addr == 0 && ns.tchk_ok
      && (R[1] & CPSR_T) && !(R[1] & 0x200u))
    {
      unsigned v = R[0];
      if (R[1] & CPSR_IT)
	{
	  /* Into the middle of an IT block (a Thumb-2 load or store in one
	     faulted, and RISC OS mapped the page): only an exception return
	     sets ITSTATE, so finish the mode switch here and return through
	     the signal frame, as the port's own handler does (HAL,
	     SetCPSR_Finish): the mode byte, the flags from r3, T and
	     ITSTATE from r1, then ldmdb r2, {r0-r3, ip, pc}. An
	     interworking load ran the rest of the block unconditionally
	     (the web browser's and Iris's WebKit, Thumb-2) */
	  unsigned *t = (unsigned *) R[2];
	  *(volatile uint8_t *) (v + VCPU_CPSR) = R[1] & 0xffu & ~CPSR_T;
	  R[16] = (R[16] & ~(CPSR_APSR | CPSR_IT | CPSR_T))
		  | (R[3] & CPSR_APSR) | (R[1] & (CPSR_IT | CPSR_T));
	  R[0] = t[-6];
	  R[1] = t[-5];
	  R[2] = t[-4];
	  R[3] = t[-3];
	  R[12] = t[-2];
	  R[15] = t[-1] & ~1u;
	  ns.it_returns++;
	  return;
	}
      R[1] &= ~CPSR_T;
      *(volatile uint8_t *) (v + VCPU_CPSR) &= ~CPSR_T;
      *(volatile unsigned *) (R[2] - 4) |= 1;
      R[15] += 4;
      ns.thumb_returns++;
      return;
    }
  if (abh_start (R, sig, code, addr))
    {
      ns.aborts++;
      return;
    }
  /* DFSR: the write bit, from the ESR a 64-bit kernel gives (data
     abort: bit 6) or the FSR a 32-bit one does (bit 11); the status from
     the kind of fault */
  unsigned err = UC_ERROR (uc), ec = err >> 26;
  unsigned wnr = (ec == 0x24 || ec == 0x25) ? (err >> 6) & 1 : (err >> 11) & 1;
  ns.last_dfar = addr;
  ns.last_dfsr = wnr << 11
		 | (sig == SIGBUS_ ? (code == 1 ? 0x1 : 0x8) : code == 2 ? 0xf : 0x7);
  dbg ("fault", addr, R[15], ns.last_dfsr | sig << 16);
  if (debug_faults)
    {
      dbg ("fault-regs", R[14], R[13], *(volatile uint8_t *) (get_tls () + VCPU_CPSR));
      /* the kernel's handler variables: UndHan, PAbHan, DAbHan (both ROMs: ZeroPage &20510000) */
      dbg ("fault-hans", *(volatile unsigned *) 0x20510120u, *(volatile unsigned *) 0x20510124u, *(volatile unsigned *) 0x20510128u);
      fault_dump (R, addr);
    }
  chain (sig == SIGBUS_ ? &ns.old_bus : &ns.old_segv, sig, si, uc);
}

