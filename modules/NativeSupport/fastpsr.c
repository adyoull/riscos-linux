/* NativeSupport: privileged instructions without a trap.
   Part of native.c (included there; not compiled on its own). */
/* ------------------------------------------------------------------------
   (0.62) An abort handler like ADFFS's runs about ten privileged
   instructions for each abort: MRS and MSR of CPSR and SPSR, MRC of DFAR
   and DFSR, MOVS pc, lr. Each was an undefined instruction and a signal
   (about 5 us on a Pi 4, 25 under QEMU), with interrupts held off
   meanwhile. The busy ones outside the ROM become branches to a veneer in
   the RMA stubs (seven words, as an MRS stub's: sync.c finds them by that):
     v0: ldr pc, v5		@ to its stub, out of a branch's reach
     v1: <the site's UDF>	@ what the stub can't do: trap, as before
     v2: ldr pc, v3
     v3: DCD site + 4
     v4: DCD <the instruction>	@ (sync.c, putting back copies)
     v5: DCD stub
     v6: DCD 0
   and the stub does it in user mode (header.s, ns_fp_tmpl). Only with the
   page tables on for now: those are for programs with such handlers.
   Off with NativeSupport$NoStubs. */
extern char ns_fp_tmpl[], ns_fp_code[], ns_fp_vmode[], ns_fp_restart[],
  ns_fp_lr[], ns_fp_val[], ns_fp_cpsr[], ns_fp_cpsri[], ns_fp_spsr[],
  ns_fp_spsri[], ns_fp_mrs[], ns_fp_load[], ns_fp_movs[], ns_fp_tmpl_end[];
#define SETCPSR_RESTART	(SETCPSR_TCHECK - 16)	/* ldrb ip, [r0, #12] */
#define FP_STUBS	0x400u			/* in the code page, after the code */
#define FP_WORDS	7
#define FP_MAX		((0xf00u - FP_STUBS) / (FP_WORDS * 4))
#define FP_V0		0xe59ff00cu		/* ldr pc, [pc, #12] */
static unsigned fp_code, fp_n;
extern unsigned ns_vmode_offsets;	/* header.s */
static unsigned *pe_l2;			/* (faults.c: the page tables are on) */

/* [a, a + 8KB), written and held back: swis_init */
static void
fp_init (unsigned a)
{
  unsigned tl = ns_fp_tmpl_end - ns_fp_tmpl, cl = ns_fp_code - ns_fp_tmpl;
  if (!ns.tchk_ok || *(volatile unsigned *) SETCPSR_RESTART != 0xe5d0c00cu
      || *(volatile unsigned *) (SETCPSR_RESTART + 4) != 0xe1dcc001u	/* bics ip, ip, r1 */
      || tl - cl > FP_STUBS)
    return;
  char *t = (char *) (a + 0x1000 - cl);
  for (unsigned i = 0; i < tl; i++)
    t[i] = ns_fp_tmpl[i];
  *(unsigned *) (t + (ns_fp_vmode - ns_fp_tmpl)) = ns_vmode_offsets;
  *(unsigned *) (t + (ns_fp_restart - ns_fp_tmpl)) = SETCPSR_RESTART;
  lsys3 (0xf0002, a, a + 0x2000, 0);
  fp_code = a + 0x1000;
}

static int
fp_veneer (const unsigned *v, unsigned site)
{
  return v[0] == FP_V0 && v[3] == site + 4;
}

static int
fp_ok (unsigned pc)
{
  return fp_code && pe_l2 && !nostubs && stubs && pc >= 0x20000000u
	 && !(pc - ROM_LO < ROM_HI - ROM_LO)
	 && pc - (unsigned) stubs >= STUBS_SIZE;
}

/* what the stub does for w: its routine, words a and b, and the register
   whose value it takes first (-1: none); 0 if it isn't one of these */
static char *
fp_what (unsigned w, unsigned *a, unsigned *b, int *rm)
{
  unsigned rd = (w >> 12) & 15, f = (w >> 16) & 15;
  *rm = -1;
  *a = *b = 0;
  int reg = (w & 0x0fb0fff0u) == 0x0120f000u;
  if (reg || (w & 0x0fb0f000u) == 0x0320f000u)
    {
      if (reg)
	{
	  *rm = w & 15;
	  if (*rm > 12)
	    return 0;
	}
      else
	*a = ror32 (w & 0xff, ((w >> 8) & 15) * 2);
      if (w & (1u << 22))			/* SPSR */
	{
	  if (!f)
	    return 0;
	  for (int i = 0; i < 4; i++)
	    if (f & (1u << i))
	      *b |= 0xffu << (8 * i);
	  return reg ? ns_fp_spsr : ns_fp_spsri;
	}
      if (!(f & 1))
	return 0;
      *b = (f & 8 ? 0xf8000000u : 0) | (f & 4 ? 0x000f0000u : 0);
      return reg ? ns_fp_cpsr : ns_fp_cpsri;
    }
  if ((w & 0x0fff0fffu) == 0x014f0000u)		/* MRS Rd, SPSR */
    {
      *a = rd;
      return rd == 13 || rd == 15 ? 0 : ns_fp_mrs;
    }
  if ((w & 0x0fff0f1fu) == 0x0e150f10u		/* MRC c5, c0 and c6, c0 */
      || (w & 0x0fff0f1fu) == 0x0e160f10u)
    {
      unsigned op2 = (w >> 5) & 7, far = f == 6;
      *a = rd;
      if (rd == 13 || rd == 15 || (op2 != 0 && op2 != (far ? 2 : 1)))
	return 0;
      *b = (unsigned) (far ? op2 ? &ns.last_ifar : &ns.last_dfar
			   : op2 ? &ns.last_ifsr : &ns.last_dfsr);
      return ns_fp_load;
    }
  if ((w & 0x0fffffffu) == 0x01b0f00eu)		/* MOVS pc, lr */
    return ns_fp_movs;
  if ((w & 0x0ffff000u) == 0x025ef000u)		/* SUBS pc, lr, # */
    {
      *a = ror32 (w & 0xff, ((w >> 8) & 15) * 2);
      return ns_fp_movs;
    }
  return 0;
}

/* From the trap, under a probe: the site at pc (the word u there stands for
   orig) a branch to its veneer */
static int
fp_make (unsigned pc, unsigned orig, unsigned u)
{
  unsigned a, b, *v = 0;
  int rm;
  char *op = fp_what (orig, &a, &b, &rm);
  if (!op || (orig >> 28) == 15)
    return 0;
  for (unsigned i = 0; i + 7 <= nstub && !v; i += 7)
    if (fp_veneer (stubs + i, pc) && stubs[i + 4] == orig)
      v = stubs + i;
  if (!v)
    {
      if (nstub + 7 > STUBS_SIZE / 4 || fp_n >= FP_MAX
	  || !branch_to (pc, (unsigned) stubs, 14)
	  || !branch_to (pc, (unsigned) stubs + STUBS_SIZE, 14))
	return 0;
      v = stubs + nstub;
      unsigned *s = (unsigned *) (fp_code + FP_STUBS + fp_n * FP_WORDS * 4);
      unsigned words = fp_code - (ns_fp_code - ns_fp_tmpl);
      unsigned val = words + (ns_fp_val - ns_fp_tmpl), lr = words + (ns_fp_lr - ns_fp_tmpl);
      s[0] = rm < 0 ? 0xe1a00000u
		    : 0xe50f0000u | (unsigned) rm << 12 | ((unsigned) (s + 2) - val);
      s[1] = 0xe50fe000u | ((unsigned) (s + 3) - lr);
      s[2] = branch_to ((unsigned) (s + 2), fp_code + (op - ns_fp_code), 14) | 0x01000000u;
      s[3] = pc + 4;
      s[4] = a;
      s[5] = b;
      s[6] = (unsigned) (v + 1);
      v[0] = FP_V0;
      v[1] = u;
      v[2] = 0xe51ff004u;			/* ldr pc, [pc, #-4] */
      v[3] = pc + 4;
      v[4] = orig;
      v[5] = (unsigned) s;
      v[6] = 0;
      lsys3 (0xf0002, (unsigned) s, (unsigned) (s + FP_WORDS), 0);
      lsys3 (0xf0002, (unsigned) v, (unsigned) (v + 7), 0);
      nstub += 7;
      fp_n++;
    }
  *(volatile unsigned *) pc = branch_to (pc, (unsigned) v, orig >> 28);
  lsys3 (0xf0002, pc, pc + 4, 0);
  ns.fp_made++;
  return 1;
}

static int
p_fp_make (void *a)
{
  struct pargs *p = a;
  return fp_make (p->lo, p->insn, p->hi);
}
