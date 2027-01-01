/* NativeSupport: which words of a piece of code are privileged instructions to rewrite (and which are data), the MRS stubs, and the patching of a range.
   Part of native.c (included there; not compiled on its own). */

/* A real processor mode in bits 0-4 */
static int
valid_mode (unsigned m)
{
  m &= 0x1f;
  return m == 0x10 || m == 0x11 || m == 0x12 || m == 0x13 || m == 0x17
	 || m == 0x1b || m == 0x1f;
}

/* (0.60) MSR CPSR_c, #i's constant sets a real mode: the 8-bit value
   rotated right by twice the rotation field. Before 0.60 only the
   unrotated form was taken, but an assembler may rotate it (extASM
   writes some: ADFFS's mode changes, David Sharp's tests), and unpatched
   such an MSR in user mode does nothing at all. Still only values that
   fit in 8 bits and are a real mode, so data is no likelier to match. */
static int
imm_mode (unsigned w)
{
  unsigned imm = w & 0xff, rot = ((w >> 8) & 15) * 2;
  /* a rotated one only if always executed: over HardDisc4 the only
     words that matched rotated were conditional (data in !Folio,
     NetSurf and PDriverPS) */
  if (rot && (w >> 28) != 14)
    return 0;
  unsigned v = rot ? (imm >> rot) | (imm << (32 - rot)) : imm;
  return v <= 0xff && valid_mode (v);
}

/* An instruction to patch? Only exact encodings (20 bits or more fixed),
   so that data is unlikely to match:
     always executed (condition AL): MRS CPSR/SPSR, MSR CPSR_c (register,
       or a constant that sets a real mode, rotated or not: 0.60), MSR SPSR (register);
     conditional MRS/MSR CPSR: only next to an AL instruction (a table of
       numbers can look like them: 8.9375 as a float is MRSMI r0, CPSR),
       or a few instructions after TEQ pc, pc (the C veneers' test), or
       next to another with the same condition;
     CPS (always unconditional).
   MSR SPSR with a constant fixes too few bits; like the other privileged
   instructions, it's undefined in user mode, and done when it traps. */
#define STUBS_SIZE	0x10000
#define LOWSTUBS	0x2000u
#define LOWSTUBS_SIZE	0x1000u
static unsigned *stubs, nstub, nlow;

/* a branch to an MRS stub (an MRS patched already, earlier in the same
   scan: UnixLib's __setup_signalhandler_stack has "mrseq r1, cpsr" two
   words before its "ldmne r0, {sp}^") */
static int
stub_branch (const unsigned *q)
{
  unsigned x = *q;
  if ((x & 0x0f000000u) != 0x0a000000u)
    return 0;
  unsigned to = (unsigned) q + 8 + ((int) (x << 8) >> 6);
  return (stubs && to - (unsigned) stubs < STUBS_SIZE)
	 || to - LOWSTUBS < LOWSTUBS_SIZE;
}

static unsigned veneer_psr;	/* sites found by the TEQ pc, pc rule */
static int debug, debug_faults;
static void dbg (const char *what, unsigned a, unsigned b, unsigned c);
static unsigned mrs_flags_left;		/* _swix's flags-only MRS, not patched */

/* (0.47) A word that an instruction near it loads as a literal is data:
     ldr  rX, [pc, #n]      (the word itself)
     ldf/stf/ldc [pc, #n]   (a double's or extended's first, second or
			     third word)
   A compiler's literal pool sits in the code, between AL instructions,
   which the rules below take for the sign of an instruction. ChartDraw and
   MultiPlot have 256000.0 there (draw units): its first word, &410F4000,
   is MRSMI r4, CPSR. Patched to a UDF, the number loaded was something
   else, and each stopped as it started with "Floating point exception:
   invalid operation". Both ways are looked at, as far as such a load can
   reach (4K; coprocessor loads 1K). */
static unsigned literals_left;
static int
literal_word (const unsigned *p, const unsigned *lo, const unsigned *hi)
{
  const unsigned *a = p - 1026 > lo && p - 1026 < p ? p - 1026 : lo;
  const unsigned *b = p + 1026 < hi && p + 1026 > p ? p + 1026 : hi;
  for (const unsigned *q = a; q < b; q++)
    {
      unsigned x = *q;
      if ((x >> 28) == 15 || q == p)
	continue;
      if ((x & 0x0f7f0000u) == 0x051f0000u)		/* LDR rX, [pc, #+-n] */
	{
	  unsigned off = x & 0xfff;
	  const unsigned *t = (const unsigned *) ((unsigned) (q + 2) + (x & 0x800000u ? off : 0u - off));
	  /* (0.61) but an always executed MSR CPSR_c or _cf, Rm behind the
	     load is taken for the instruction it is: code templates have
	     such loads that aren't one yet (ADFFS's JIT has nine: the next
	     template's "LDR Rx, [pc, #-n]" has its offset put in later), and
	     a real one gets the UDF, which works wherever it's put. A load
	     from before it still says "leave this" (Jon Abbott's and David
	     Sharp's marks for code they copy). */
	  if (t == p && !(off & 3)
	      && ((x & 0x800000u) || (*p & 0xfff7fff0u) != 0xe121f000u))
	    return 1;
	}
      else if ((x & 0x0f1f0000u) == 0x0d1f0000u)	/* LDC [pc, #+-n] (LDF) */
	{
	  unsigned off = (x & 0xff) * 4;
	  const unsigned *t = (const unsigned *) ((unsigned) (q + 2) + (x & 0x800000u ? off : 0u - off));
	  if (p >= t && p <= t + 2)
	    return 1;
	}
    }
  return 0;
}

static int psr_insn_1 (const unsigned *p, const unsigned *lo, const unsigned *hi);
static int
psr_insn (const unsigned *p, const unsigned *lo, const unsigned *hi)
{
  if (!psr_insn_1 (p, lo, hi))
    return 0;
  if (literal_word (p, lo, hi))
    {
      literals_left++;
      if (debug_faults)
	dbg ("fault-literal-left", (unsigned) p, *p, p - lo);
      return 0;
    }
  return 1;
}

static int
psr_insn_1 (const unsigned *p, const unsigned *lo, const unsigned *hi)
{
  unsigned w = *p, cond = w >> 28;
  if ((w & 0xfff1fe20u) == 0xf1000000u)			/* CPS */
    {
      /* (next to an ordinary AL instruction, as real code is: data
	 matches CPS easily) */
      if (!((w & 0x000e0000u) != 0 && (!(w & 0x20000u) || valid_mode (w))))
	return 0;
      /* (0.48) and a CPS the processor would take: interrupts enabled or
	 disabled name at least one of A, I, F; a mode change alone names
	 none; without a mode change the mode bits are zero. OvationPro's
	 image has &F10C0098 and &F10C0099 in a table (CPSID with mode
	 bits and no mode change): patched while it was being unsqueezed,
	 they spoiled the compressed data and it stopped as it started,
	 "undefined instruction at &8070". */
      {
	unsigned imod = (w >> 18) & 3, m = (w >> 17) & 1, aif = (w >> 6) & 7;
	if (imod == 1 || (imod >= 2 ? aif == 0 : (!m || aif != 0))
	    || (!m && (w & 0x1f)))
	  return 0;
      }
      for (int d = -2; d <= 2; d++)
	if (d && p + d >= lo && p + d < hi && (p[d] >> 28) == 14)
	  return 1;
      return 0;
    }
  if (cond == 15)
    return 0;
  /* The C libraries' _swix (UnixLib's, after its SWI): the flags the SWI
     returned, read the way that works on 26- and 32-bit processors:
       mov ip, #0; mrs ip, CPSR; teq ip, #0; ...; andne ip, ip, #&F0000000
     Only the flags (NZCV) are kept, and those are the processor's own in
     any mode, so the real MRS is right: left alone, it doesn't trap. (A
     UDF there trapped at every _swix: 7.6 million times in one ROBench
     run on a Pi 4, a signal each.) */
  if ((w & 0xffff0fffu) == 0xe10f0000u && p > lo && p + 1 < hi)
    {
      unsigned rd = (w >> 12) & 15;
      if (rd != 15 && p[-1] == (0xe3a00000u | (rd << 12))
	  && p[1] == (0xe3300000u | (rd << 16)))
	for (int d = 2; d <= 7 && p + d < hi; d++)
	  if ((p[d] & 0x0fffffffu) == (0x0200020fu | (rd << 16) | (rd << 12)))
	    {
	      mrs_flags_left++;
	      return 0;
	    }
    }
  int cpsr = 0, spsr = 0;
  if ((w & 0x0fff0fffu) == 0x010f0000u)			/* MRS Rd, CPSR */
    cpsr = ((w >> 12) & 15) != 15;
  else if ((w & 0x0ff0fff0u) == 0x0120f000u)		/* MSR CPSR_c.., Rm */
    cpsr = (w >> 16) & 1;
  else if ((w & 0x0ff0f000u) == 0x0320f000u)		/* MSR CPSR_c.., #i */
    cpsr = ((w >> 16) & 1) && imm_mode (w);
  else if ((w & 0x0fff0fffu) == 0x014f0000u)		/* MRS Rd, SPSR */
    spsr = ((w >> 12) & 15) != 15;
  else if ((w & 0x0ff0fff0u) == 0x0160f000u)		/* MSR SPSR_.., Rm */
    spsr = ((w >> 16) & 15) != 0;
  if (cond == 14)
    return cpsr || spsr;
  if (!cpsr)
    return 0;
  /* Thumb-2 code read as ARM words: a 32-bit branch (B<c>.W, B.W, BL:
     first halfword F000-F7FF, second with its top bit set) is a
     conditional MSR CPSR, Rm to the rules below when its offset is
     right. Iris's JavaScriptCore has two in its interpreter (LLInt, in
     the shared library): "beq.w" after a call's slow path, F000 812D,
     is MSRHI CPSR_fsc, r0. Patched to a UDF, the Thumb code ran two
     other instructions instead and went to "throw" with no exception
     pending: the web process aborted (bbc.co.uk). Real ARM code doesn't
     write the CPSR under HI, LS, GE, LT or LE. */
  if ((w & 0xf800u) == 0xf000u && (w >> 31))
    return 0;
  for (int d = -2; d <= 2; d++)
    if (d && p + d >= lo && p + d < hi && (p[d] >> 28) == 14)
      return 1;
  /* the C veneers' (CMHG's) 26- or 32-bit test a few instructions before:
       teq pc, pc ... mrseq r6, CPSR; biceq r3, r6, #15; orreq r3, r3, #3
     with no AL instruction next to the MRS. Left alone, it reads the real
     (user) mode, and the veneer's way back "restores" user mode in the
     middle of an interrupt or event: NetTime's, every few seconds. */
  for (int d = 1; d <= 6; d++)
    if (p - d >= lo && p[-d] == 0xe13f000fu)
      {
	veneer_psr++;
	return 1;
      }
  /* or next to another conditional MRS/MSR CPSR with the same condition:
       mrseq r6, CPSR; msreq CPSR_c, r3; msreq CPSR_c, r6
     (a veneer built in the RMA at run time: two such encodings in a row
     are code, not data) */
  for (int d = -2; d <= 2; d++)
    if (d && p + d >= lo && p + d < hi && (p[d] >> 28) == cond
	&& ((p[d] & 0x0fff0fffu) == 0x010f0000u
	    /* (an MSR that sets the control field, as such a veneer's
	       does: a table in Iris's libwebkit2gtk .rodata has
	       &0128F006, &012FF007 side by side) */
	    || ((p[d] & 0x0ff0fff0u) == 0x0120f000u && (p[d] & 0x10000u))
	    || stub_branch (p + d)))
      {
	veneer_psr++;
	return 1;
      }
  /* or next to one of those patched already (earlier in this scan) */
  for (int d = -2; d <= -1; d++)
    {
      const struct site *t = p + d >= lo ? site_at ((unsigned) (p + d), p[d])
					 : NULL;
      if (t && t->kind == KIND_PSR && t->orig >> 28 == cond
	  && ((t->orig & 0x0fff0fffu) == 0x010f0000u
	      || (t->orig & 0x0ff0fff0u) == 0x0120f000u))
      {
	veneer_psr++;
	return 1;
      }
    }
  /* not patched (it may be data): with fault reports on, say where, so
     that one which is really code can be found */
  static int skipped_logged;
  if (debug_faults && skipped_logged < 60)
    {
      skipped_logged++;
      dbg ("fault-psr-left", (unsigned) p, w, p - lo);
    }
  return 0;
}

/* MRS Rd, CPSR without a signal: a branch (same condition) to a stub,
     mrc   p15, 0, Rd, c13, c0, 3	@ the vcpu (TLS)
     ldrb  Rd, [Rd, #13]		@ its CPSR byte: mode, I, F
     orrmi Rd, Rd, #&80000000		@ and the flags
     orreq Rd, Rd, #&40000000
     orrcs Rd, Rd, #&20000000
     orrvs Rd, Rd, #&10000000
     b     <the instruction after>
   Nothing else is changed and no memory is used (sp needn't be a stack:
   it isn't always where MRS is). Q and GE read as 0: code saving the
   interrupt state with MRS and putting it back with MSR CPSR_c, as such
   code does, doesn't see them.
   The stubs are in the RMA, within a branch's reach of the RMA's modules,
   and in a page mapped at &2000 (the port leaves &1000-&2FFF unmapped, as
   a guard: &1000-&1FFF still is), within reach of application space's
   first 32MB. A stub is shared by sites at the same address with the same
   register (tasks running the same library). Other code gets UDF. */

static int nostubs, traptest, nosyncpatch, skipsqueezed = 1;

static unsigned
branch_to (unsigned from, unsigned to, unsigned cond)
{
  int off = (int) (to - (from + 8));
  if (off < -0x2000000 || off >= 0x2000000)
    return 0;
  return cond << 28 | 0x0a000000u | (((unsigned) off >> 2) & 0xffffff);
}

/* LoadUsrRegisters' Thumb fix (see KIND_LUR in ill_body) without a
   signal: its first instruction (mov r9, lr) becomes a branch to a stub
   that does the fix in user-mode instructions:
     tst   r3, #&20			@ returning to Thumb code?
     bicne r3, r3, #&20		@ then without the T bit,
     ldrne r9, [r1, #60]		@ and with bit 0 of the pc set
     orrne r9, r9, #1
     strne r9, [r1, #60]
     mov   r9, lr			@ the instruction it replaces
     b     LoadUsrRegisters + 4
   (r9 and the flags are free here: the next instruction sets r9 and the
   routine ends by loading the PSR from r3.) The kernel returns to user
   mode through it, so it is called very often: as a trapping site it cost
   a signal each time (2.3 million in a RiscOSM map draw, about 10 s on a
   Pi 4). The stub goes in the ROM image's unused fill (&FF bytes) near
   its end, within a branch's reach; if there is none, the trap is used. */
static void sync_code (unsigned lo, unsigned hi);
static int rom_writable (unsigned lo, unsigned hi, int on);

static int
lur_stub (void)
{
  unsigned lur = LOADUSRREGISTERS;
  if (*(volatile unsigned *) lur != 0xe1a0900eu)	/* mov r9, lr */
    return 0;
  /* the highest 16 words of fill, below the last 1KB (signatures) */
  unsigned *slot = NULL;
  for (unsigned a = ROM_HI - 1024 - 64; a >= ROM_HI - 0x80000u; a -= 64)
    {
      unsigned *q = (unsigned *) a;
      int i = 0;
      while (i < 16 && q[i] == 0xffffffffu)
	i++;
      if (i == 16)
	{
	  slot = q;
	  break;
	}
    }
  if (!slot)
    return 0;
  unsigned to = branch_to (lur, (unsigned) slot, 14);
  unsigned back = branch_to ((unsigned) (slot + 9), lur + 4, 14);
  if (!to || !back)
    return 0;
  if (!rom_writable ((unsigned) slot, (unsigned) (slot + 10), 1))
    return 0;
  /* Inside an IT block (ITSTATE in r3) the T bit stays: the mode
     switch's T check then stops in fault_body, which returns through the
     signal frame (only that can set ITSTATE) */
  slot[0] = 0xe3130406u;	/* tst r3, #&06000000 */
  slot[1] = 0x03130cfcu;	/* tsteq r3, #&FC00 */
  slot[2] = 0x1a000004u;	/* bne slot+8 */
  slot[3] = 0xe3130020u;	/* tst r3, #&20 */
  slot[4] = 0x13c33020u;	/* bicne r3, r3, #&20 */
  slot[5] = 0x1591903cu;	/* ldrne r9, [r1, #60] */
  slot[6] = 0x13899001u;	/* orrne r9, r9, #1 */
  slot[7] = 0x1581903cu;	/* strne r9, [r1, #60] */
  slot[8] = 0xe1a0900eu;	/* mov r9, lr */
  slot[9] = back;
  rom_writable ((unsigned) slot, (unsigned) (slot + 10), 0);
  sync_code ((unsigned) slot, (unsigned) (slot + 10));
  if (!rom_writable (lur, lur + 4, 1))
    return 0;
  *(volatile unsigned *) lur = to;
  rom_writable (lur, lur + 4, 0);
  sync_code (lur, lur + 4);
  ns.lur_stubbed = 1;
  return 1;
}

static int
mrs_stub (unsigned *p)
{
  unsigned w = *p, rd = (w >> 12) & 15, cond = w >> 28;
  if (nostubs || rd == 13 || rd == 15)
    return 0;
  unsigned *s = NULL, *base, *n, max;
  if (stubs && branch_to ((unsigned) p, (unsigned) stubs, 14)
      && branch_to ((unsigned) p, (unsigned) stubs + STUBS_SIZE, 14))
    {
      base = stubs;
      n = &nstub;
      max = STUBS_SIZE / 4;
    }
  else if (nlow != ~0u && branch_to ((unsigned) p, LOWSTUBS, 14)
	   && branch_to ((unsigned) p, LOWSTUBS + LOWSTUBS_SIZE, 14))
    {
      base = (unsigned *) LOWSTUBS;
      n = &nlow;
      max = LOWSTUBS_SIZE / 4;
    }
  else
    return 0;
  /* one already for this site (another task's copy of the same code)? */
  for (unsigned i = 0; i + 7 <= *n; i += 7)
    if (base[i] == (0xee1d0f70u | rd << 12)
	&& base[i + 6] == branch_to ((unsigned) (base + i + 6), (unsigned) (p + 1), 14))
      {
	if (debug_faults && (unsigned) p < 0x20000000u)
	  dbg ("fault-site-mrs", (unsigned) p, *p, 0);
	*p = branch_to ((unsigned) p, (unsigned) (base + i), cond);
	ns.stubbed++;
	return 1;
      }
  if (*n + 7 > max)
    {
      ns.full++;
      return 0;
    }
  s = base + *n;
  unsigned br = branch_to ((unsigned) p, (unsigned) s, cond);
  unsigned back = branch_to ((unsigned) (s + 6), (unsigned) (p + 1), 14);
  if (!br || !back)
    return 0;
  int low = base == (unsigned *) LOWSTUBS;
  if (low)
    lsys3 (SYS_mprotect, LOWSTUBS, LOWSTUBS_SIZE, 7);
  s[0] = 0xee1d0f70u | rd << 12;			/* mrc (TLS) */
  s[1] = 0xe5d0000du | rd << 16 | rd << 12;		/* ldrb rd, [rd, #13] */
  s[2] = 0x43800102u | rd << 16 | rd << 12;		/* orrmi #&80000000 */
  s[3] = 0x03800101u | rd << 16 | rd << 12;		/* orreq #&40000000 */
  s[4] = 0x23800202u | rd << 16 | rd << 12;		/* orrcs #&20000000 */
  s[5] = 0x63800201u | rd << 16 | rd << 12;		/* orrvs #&10000000 */
  s[6] = back;
  if (low)
    lsys3 (SYS_mprotect, LOWSTUBS, LOWSTUBS_SIZE, 5);
  *n += 7;
  lsys3 (0xf0002, (unsigned) s, (unsigned) (s + 7), 0);	/* cacheflush */
  *p = br;
  ns.stubbed++;
  return 1;
}

/* (0.53) MSR CPSR_fsxc, Rm without a signal: a branch (same condition) to
   a stub that goes through the port's own routine, as the port's PVOps
   code does:
     tst   sp, #&05800000		@ sp on one of RISC OS's own stacks,
     cmpeq sp, #&FA000000		@ in &FA000000-&FA7FFFFF?
     blo   1f				@ no: trap
     push  {r0-r3, ip, lr}		@ the frame SetCPSR_fs_unstack takes
     bic   r1, Rm, #&FF00		@ as psr.c: all but x,
     bic   r1, r1, #&20			@ and not T
     add   lr, pc, #0			@ the routine returns to lr + 4: the b
     ldr   pc, [pc, #-4]
     DCD   SetCPSR_fs_unstack
     b     <the instruction after>
   1:UDF   #n				@ the MSR, as a site: psr.c does it
     b     <the instruction after>
   The routine takes the frame off the stack it's on, switches the banked
   sp and lr when the mode changes, keeps user mode's mode byte (a program
   can't leave user mode this way, as on a real processor), delivers an
   interrupt that clearing I lets in, and puts back r0-r3, ip and lr.
   The frame needs a stack, and sp isn't always one: in SYS and user mode it
   is the program's own, and what is below it is the program's data. So sp
   is looked at first: the port has the IRQ, SVC, ABT and UND stacks at
   &FA100000, &FA200000, &FA300000 and &FA400000, and nothing else near.
   Any other sp takes the trap, where psr.c writes nothing below it. An
   interrupt may come between any two of these: it leaves sp and the flags
   as they were, and what is below sp on those stacks is free, as RISC OS's
   interrupt code uses it too.
   Only this form: the flags are free for the test, as the MSR sets them
   all. MSR CPSR_c keeps them, and there is no register to save them in, nor
   memory an interrupt's own MSR couldn't overwrite; so it
   traps again, like the other forms. The busy one is ARMEABISupport's MSR
   CPSR_fsxc, r8, in its SWIs: 1.23 million signals while a Quake 3 level
   loaded, about 8% of the time (asked for by RoWin).
   Two of an MRS stub's seven-word places, in the same area (sync.c finds
   both by them), so only for code within reach of the RMA: the ROM's
   emulated modules (sound, MbufManager) are beyond it and still trap. Off
   with NativeSupport$NoStubs or NativeSupport$NoMSRStubs. */
static int nomsrstubs;
#define MSR_STUB_WORDS	14
#define MSR_STUB_BACK	9		/* its b to the instruction after */
#define MSR_STUB_UDF	10
#define STUB_TST	0xe31d0658u	/* tst sp, #&05800000 */

/* the MSR a stub stands for (sync.c, putting back copies): cond is the
   branch's */
static int
msr_stub_orig (const unsigned *st, unsigned cond, unsigned *orig)
{
  if (st[0] != STUB_TST)
    return 0;
  *orig = cond | 0x012ff000u | ((st[4] >> 16) & 15);
  return 1;
}

static int
msr_stub (unsigned *p)
{
  unsigned w = *p, cond = w >> 28, rm = w & 15;
  if (nostubs || nomsrstubs || !ns.psr_ok || !stubs
      || (w & 0x0ffffff0u) != 0x012ff000u || rm == 13 || rm == 15)
    return 0;
  unsigned *base = stubs, *n = &nstub, max = STUBS_SIZE / 4;
  if (!branch_to ((unsigned) p, (unsigned) base, 14)
      || !branch_to ((unsigned) p, (unsigned) base + STUBS_SIZE, 14))
    return 0;
  unsigned s1 = 0xe3c01cffu | rm << 16;		/* bic r1, Rm, #&FF00 */
  for (unsigned i = 0; i + MSR_STUB_WORDS <= *n; i += 7)
    if (base[i] == STUB_TST && base[i + 4] == s1
	&& base[i + MSR_STUB_BACK]
	   == branch_to ((unsigned) (base + i + MSR_STUB_BACK), (unsigned) (p + 1), 14))
      {
	*p = branch_to ((unsigned) p, (unsigned) (base + i), cond);
	ns.msr_stubbed++;
	return 1;
      }
  if (*n + MSR_STUB_WORDS > max)
    {
      ns.full++;
      return 0;
    }
  unsigned *s = base + *n;
  unsigned br = branch_to ((unsigned) p, (unsigned) s, cond);
  unsigned back = branch_to ((unsigned) (s + MSR_STUB_BACK), (unsigned) (p + 1), 14);
  if (!br || !back)
    return 0;
  s[MSR_STUB_UDF] = (w & 0x0fffffffu) | 0xe0000000u;	/* (the branch has the condition) */
  if (!site_add (s + MSR_STUB_UDF, KIND_PSR))
    return 0;
  s[0] = STUB_TST;
  s[1] = 0x035d04fau;			/* cmpeq sp, #&FA000000 */
  s[2] = 0x3a000006u;			/* blo s + 10 */
  s[3] = 0xe92d500fu;			/* push {r0-r3, ip, lr} */
  s[4] = s1;
  s[5] = 0xe3c11020u;			/* bic r1, r1, #&20 */
  s[6] = 0xe28fe000u;			/* add lr, pc, #0 */
  s[7] = 0xe51ff004u;			/* ldr pc, [pc, #-4] */
  s[8] = SETCPSR_FS_UNSTACK;
  s[MSR_STUB_BACK] = back;
  s[11] = branch_to ((unsigned) (s + 11), (unsigned) (p + 1), 14);
  s[12] = s[13] = 0;
  *n += MSR_STUB_WORDS;
  lsys3 (0xf0002, (unsigned) s, (unsigned) (s + MSR_STUB_WORDS), 0);	/* cacheflush */
  *p = br;
  ns.msr_stubbed++;
  return 1;
}

/* LDM/STM ^ of the user registers (no pc), with r13 or r14 in the list:
   in user mode a processor may trap it (QEMU, the Cortex-A72) or just do
   a plain LDM/STM (the Cortex-A78C and X1C), which loads the real r13/r14
   instead of the user bank's: the C library's way back to a program
   ("ldmdb lr, {r0-lr}^; nop; ldm lr, {pc}^") then returns through the
   program's lr. So such code is patched, as the PSR instructions are -
   but these encodings fix few bits, so only next to privileged code. */
static unsigned da_place (unsigned *R);
static char pi_model[64];
static char da_name[32];
static char da_high[128];
static unsigned userbank_sites;

static int
priv_near (const unsigned *q)
{
  unsigned x = *q;
  if (stub_branch (q))
    return 1;
  /* (not LDM {..pc}^: it fixes too few bits - Thumb-2 code read as ARM
     words matches it, as Iris's JavaScript does) */
  return (x & 0x0fbf0fffu) == 0x010f0000u		/* MRS CPSR/SPSR */
	 || (x & 0x0fb0fff0u) == 0x0120f000u		/* MSR reg */
	 || (x & 0xffb0f000u) == 0xe320f000u		/* MSR imm (AL) */
	 || (x & 0x0fffffffu) == 0x01b0f00eu		/* MOVS pc, lr */
	 || (x & 0x0ffff000u) == 0x025ef000u		/* SUBS pc, lr, # */
	 || (x & 0x0f0fffffu) == 0x0f000016u		/* SWI (X)OS_EnterOS */
	 || udf_imm (x) >= UDF_BASE;			/* patched already */
}

static int
userbank_insn (const unsigned *p, const unsigned *lo, const unsigned *hi)
{
  unsigned w = *p;
  /* with r13 or r14 (the banked ones: for the others it makes no
     difference), conditional or not: UnixLib's thread switch has
     "ldmne r0, {sp}^" */
  if ((w >> 28) == 15 || (w & 0x0e400000u) != 0x08400000u
      || !(w & 0x6000u))
    return 0;
  if ((w & (1u << 20)) && (w & 0x8000u))
    return 0;				/* exception return: always traps */
  /* and the list one run of registers, without pc ({r0-lr}, {sp, lr},
     {sp}...: what such code saves and loads; Thumb-2 code read as ARM
     words has scattered lists) */
  unsigned list = w & 0xffffu;
  if ((w & (1u << 21)) || ((w >> 16) & 15) == 15 || (list & 0x8000u)
      || ((list + (list & -list)) & list))
    return 0;
  for (int d = -4; d <= 4; d++)
    if (d && p + d >= lo && p + d < hi && priv_near (p + d))
      {
	userbank_sites++;
	if (debug_faults && userbank_sites <= 60)
	  dbg ("fault-userbank", (unsigned) p, w, p[d]);
	return 1;
      }
  return 0;
}

/* A skipped trap that would be skipped every time: the 26/32-bit test
   "TEQ pc, pc; LDMNE sp!, {..., pc}^" in modules' SWI and service exits
   (IXSupport's, BufferManager's, the Toolbox's: 5 million traps in a
   35-minute session on a Pi 4, about 5 us each). On a 32-bit processor
   TEQ pc, pc always sets Z, so the LDMNE never runs: it becomes a NOP and
   traps no more. Only in the ROM and in modules that say they're 32-bit
   (not 26-bit ones, which Aemulor runs as on a 26-bit processor, nor code
   made at run time, nor application space, whose code a program can copy
   out as data and write to a file). */
#define ROMOS_LO 0x20810000u
#define ROMOS_HI 0x20C00000u
static unsigned rma_lo, rma_hi;		/* the RMA (its largest size) */
#define NOPS_MAX 1024
static unsigned nop_addr[NOPS_MAX], nop_orig[NOPS_MAX], nnops;
static int nocondnop;			/* NativeSupport$NoCondNOP */
static int priv_form (unsigned w);
/* a privileged instruction with condition NE straight after TEQ pc, pc,
   outside application space: never run */
/* an NE instruction that leaves the flags and pc alone (so the one after
   it still follows the TEQ pc, pc): LDMNE/LDRNE not of pc, a data
   operation without S not to pc, STMNE/STRNE */
static int
ne_passes (unsigned x)
{
  if ((x >> 28) != 1)
    return 0;
  unsigned op = (x >> 25) & 7;
  if (op == 4)					/* LDM/STM */
    return !((x >> 20) & 1) || !(x & (1u << 15));
  if (op == 2 || op == 3)			/* LDR/STR */
    return (x & (1u << 4)) && op == 3 ? 0 : !((x >> 20) & 1) || ((x >> 12) & 15) != 15;
  if (op == 0 || op == 1)			/* data processing */
    return !((x >> 20) & 1) && ((x >> 12) & 15) != 15
	   && (op == 1 || (x & 0x90u) != 0x90u);
  return 0;
}

static int
cond_never (const unsigned *p)
{
  if (nocondnop || (unsigned) p < 0x20000000u || (p[0] >> 28) != 1
      || !priv_form (p[0]))
    return 0;
  /* straight after TEQ pc, pc, or after one or two other NE
     instructions that follow it:
       teq pc, pc; ldmnefd sp!, {r1-r9, lr}; orrnes pc, lr, #V_bit */
  for (int d = 1; d <= 3; d++)
    {
      if (p[-d] == 0xe13f000fu)
	return 1;
      if (!ne_passes (p[-d]))
	return 0;
    }
  return 0;
}

/* found as code is patched (the ROM's and modules' ranges, made writable
   by the caller): made NOPs before they ever trap */
static unsigned
cond_nop_range (unsigned lo, unsigned hi)
{
  unsigned n = 0;
  for (unsigned *p = (unsigned *) (lo & ~3u) + 1; p < (unsigned *) (hi & ~3u); p++)
    if (cond_never (p))
      {
	/* (outside the ROM: kept, so that a module's code saved to a
	   file gets the instruction back - write_fixed) */
	if ((unsigned) p - ROM_LO >= ROM_HI - ROM_LO)
	  {
	    unsigned k;
	    for (k = 0; k < nnops && nop_addr[k] != (unsigned) p; k++)
	      ;
	    if (k == nnops && nnops < NOPS_MAX)
	      nnops++;
	    if (k < NOPS_MAX)
	      nop_addr[k] = (unsigned) p, nop_orig[k] = *p;
	  }
	*p = 0xe1a00000u;				/* MOV r0, r0 */
	n++;
      }
  ns.cond_nopped += n;
  return n;
}

/* A module that says it's 32-bit (its flags word, bit 0). Only those are
   changed: a 26-bit module (Aemulor runs them, emulating a 26-bit
   processor) takes the LDMNE ^ after TEQ pc, pc, as on a 26-bit machine,
   and other code made at run time (Aemulor's, a JIT's) is left alone. */
static int
module_32bit (unsigned base, unsigned len)
{
  if (len <= 0x34)
    return 0;
  unsigned off = *(volatile unsigned *) (base + 0x30);
  return off >= 0x34 && off < len && !(off & 3)
	 && (*(volatile unsigned *) (base + off) & 1);
}

/* one in the ROM that trapped all the same */
static void
cond_nop (unsigned pc, unsigned w)
{
  (void) w;
  if (!cond_never ((const unsigned *) pc) || pc - ROMOS_LO >= ROMOS_HI - ROMOS_LO
      || !rom_writable (pc, pc + 4, 1))
    return;
  *(volatile unsigned *) pc = 0xe1a00000u;		/* MOV r0, r0 */
  rom_writable (pc, pc + 4, 0);
  lsys3 (0xf0002, pc, pc + 4, 0);			/* cacheflush */
  ns.cond_nopped++;
}

/* (0.51) An ELF file's tables before its code. SOManager synchronises a
   shared library from its base (the ELF header) to the end of its
   read-execute segment, which holds .hash, .dynsym, .dynstr, .rel.dyn and
   .rel.plt before .init, .plt and .text. Relocations are pairs (r_offset,
   r_info): libMesaGPU 20.3.5-27's .rel.dyn has R_ARM_RELATIVE entries for
   &0125F000, &0125F004... (&17 between them), which read as MSREQ
   CPSR_sc, r0, r4..., each next to another with the same condition: one
   became a UDF, and the dynamic loader stopped every program that loaded
   it with "Text relocation of data symbol" at offset &E7F11BFC. The
   tables are found from the dynamic section (PT_DYNAMIC; in the data
   segment, past the range: read with safe_rd) and are not scanned: from
   the header up to the end of the last of them, if that is before the
   code (DT_INIT). */
static int safe_rd (unsigned addr, unsigned *v);
static unsigned elf_skipped, elf_skipped_bytes;

static int
elf_rd (unsigned a, unsigned lo, unsigned hi, unsigned *v)
{
  if (a >= lo && a + 4 <= hi && a + 4 > a && !(a & 3))
    {
      *v = *(const unsigned *) a;
      return 1;
    }
  return safe_rd (a, v);
}

static unsigned
elf_code_from (unsigned lo, unsigned hi)
{
  const unsigned *w = (const unsigned *) lo;
  if ((lo & 3) || hi - lo < 52 || w[0] != 0x464c457fu	/* \x7FELF */
      || (w[1] & 0xffffu) != 0x0101u			/* 32-bit, little-endian */
      || (w[4] >> 16) != 40)				/* EM_ARM */
    return lo;
  unsigned phoff = w[7], phent = w[10] >> 16, phnum = w[11] & 0xffffu;
  if (phent < 32 || phnum == 0 || phnum > 64 || phoff > hi - lo
      || phnum * phent > hi - lo - phoff)
    return lo;
  unsigned base_v = ~0u, dyn_v = 0, dyn_n = 0;
  for (unsigned i = 0; i < phnum; i++)
    {
      const unsigned *ph = (const unsigned *) (lo + phoff + i * phent);
      if (ph[0] == 1 && ph[1] == 0)			/* PT_LOAD from the header */
	base_v = ph[2];
      else if (ph[0] == 2)				/* PT_DYNAMIC */
	dyn_v = ph[2], dyn_n = ph[5] / 8;
    }
  if (base_v == ~0u || !dyn_v || dyn_v < base_v)
    return lo;
  if (dyn_n > 128)
    dyn_n = 128;
  unsigned dyn = lo + (dyn_v - base_v);
  unsigned rel = 0, relsz = 0, jmprel = 0, pltsz = 0, str = 0, strsz = 0;
  unsigned hash = 0, gnuhash = 0, sym = 0, init = 0;
  for (unsigned i = 0; i < dyn_n; i++)
    {
      unsigned tag, val;
      if (!elf_rd (dyn + i * 8, lo, hi, &tag) || !elf_rd (dyn + i * 8 + 4, lo, hi, &val))
	return lo;
      if (tag == 0)					/* DT_NULL */
	break;
      switch (tag)
	{
	case 2: pltsz = val; break;			/* DT_PLTRELSZ */
	case 4: hash = val; break;			/* DT_HASH */
	case 5: str = val; break;			/* DT_STRTAB */
	case 6: sym = val; break;			/* DT_SYMTAB */
	case 10: strsz = val; break;			/* DT_STRSZ */
	case 12: init = val; break;			/* DT_INIT */
	case 17: rel = val; break;			/* DT_REL */
	case 18: relsz = val; break;			/* DT_RELSZ */
	case 23: jmprel = val; break;			/* DT_JMPREL */
	case 0x6ffffef5u: gnuhash = val; break;		/* DT_GNU_HASH */
	}
    }
  /* the end of the last table (each an address in the file's own
     numbering: from base_v) */
  unsigned end = 0, first = ~0u;
  unsigned t[5][2] = { { rel, relsz }, { jmprel, pltsz }, { str, strsz },
		       { sym, 0 }, { hash, 0 } };
  for (int k = 0; k < 5; k++)
    if (t[k][0])
      {
	if (t[k][0] < base_v || t[k][1] > 0x10000000u)
	  return lo;
	if (t[k][0] < first)
	  first = t[k][0];
	if (t[k][0] + t[k][1] > end)
	  end = t[k][0] + t[k][1];
      }
  if (gnuhash && gnuhash < first)
    first = gnuhash;
  /* only tables between the program headers and the code, all in range */
  if (!end || first < base_v + phoff + phnum * phent
      || (init && end > init) || end - base_v > hi - lo)
    return lo;
  elf_skipped++;
  elf_skipped_bytes += end - base_v;
  if (debug_faults)
    dbg ("fault-elf-tables", lo, lo + (end - base_v), init);
  return (lo + (end - base_v) + 3) & ~3u;
}

/* (0.60) Stubs straight away only in the ROM. Elsewhere (modules in the
   RMA, code put there) an MRS or MSR CPSR starts as a UDF, and becomes a
   branch to a stub once it has trapped STUB_AFTER times from where it was
   patched (stub_hot, from the trap). A branch is relative to where it is:
   code that copies its own instructions somewhere else (ADFFS copies its
   Error and Exit handlers into an RMA block at start-up, without
   OS_SynchroniseCodeAreas) copied the branch too, and the copy jumped
   to wherever the branch then pointed (ZeroPain's workspace, Jon Abbott's
   find). A UDF works anywhere (site_at takes a PSR site's UDF at any
   address). Code copied after it has become hot still copies the branch,
   as before; such code is rarer than code copied once at start-up. */
#define STUB_AFTER 32
static int
in_rom (const unsigned *p)
{
  return (unsigned) p - ROM_LO < ROM_HI - ROM_LO;
}

/* From the trap (a signal handler: no SWIs; the site is known to be
   readable, as it just trapped): the site at pc, a PSR site's own UDF,
   has trapped often enough. Returns 1 if it is now a branch to a stub. */
static int
stub_hot (struct site *s, unsigned pc)
{
  unsigned *p = (unsigned *) pc;
  if (s->addr != pc || s->kind != KIND_PSR || in_rom (p) || pc < 0x20000000u)
    return 0;
  /* (not a stub's own UDF, the way out for what it can't do: that became
     a branch to another stub, whose UDF did the same, until the stubs'
     memory was full; 0.60) */
  if (stubs && pc - (unsigned) stubs < STUBS_SIZE)
    return 0;
  unsigned u = *p;
  *p = s->orig;
  int ok = (s->orig & 0x0fff0fffu) == 0x010f0000u ? mrs_stub (p) : msr_stub (p);
  if (!ok)
    *p = u;
  lsys3 (0xf0002, pc, pc + 4, 0);	/* cacheflush */
  if (ok)
    ns.stubbed_late++;
  return ok;
}

static unsigned
patch_range (unsigned lo, unsigned hi)
{
  unsigned n = 0;
  lo = elf_code_from (lo, hi);
  unsigned *a = (unsigned *) (lo & ~3u), *b = (unsigned *) (hi & ~3u);
  for (unsigned *p = a; p < b; p++)
    if (userbank_insn (p, a, b) && !literal_word (p, a, b))
      n += site_add (p, KIND_PSR);
    else if (psr_insn (p, a, b))
      {
	/* MRS rd, CPSR: a branch to a stub (no signal), but not in
	   application space: a program's image may be copied out as data
	   (CMHG's veneer templates in the DDE's ROM build), and a copy of
	   the branch can't be told from any other branch there; a UDF can,
	   and is put back as it's written to a file (unpatch_copies) */
	if ((*p & 0x0fff0fffu) == 0x010f0000u && in_rom (p) && mrs_stub (p))
	  n++;
	else if (in_rom (p) && msr_stub (p))
	  n++;
	else if (site_add (p, KIND_PSR))
	  n++;
      }
  return n;
}

static void
sync_code (unsigned lo, unsigned hi)
{
  regs r = {{ 1, lo, hi }};
  swix_regs (OS_SynchroniseCodeAreas, &r);
}

/* Make ROM pages writable around [lo, hi) while patching them */
static int
rom_writable (unsigned lo, unsigned hi, int on)
{
  lo &= ~0xfffu;
  hi = (hi + 0xfff) & ~0xfffu;
  return lsys3 (SYS_mprotect, lo, hi - lo, on ? 7 : 5) == 0;
}

