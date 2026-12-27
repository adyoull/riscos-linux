/* NativeSupport: (0.54) code that reads its own instructions as data.
   Part of native.c (included there; not compiled on its own).

   Aemulor's start-up (its module's init entry) decrypts the module in
   place, and folds its own code into the key: each word it decrypts at
   offset A is XORed with the word at A + D, already decrypted or, near
   the top, the start-up code itself. So the MRS and MSR CPSR_c
   instructions that Service_ModulePreInit patches (to branches to stubs,
   or UDFs with NativeSupport$NoStubs) are read back as the patched words,
   and every word on a chain below each, D apart, comes out XORed with
   (original ^ patched): 7 sites, about 900 words. Its own check (the
   start-up code against its decrypted copy, the same distance apart)
   can't see it. The first wrong word run was an STRHS in its RMA-zeroing
   loop (+&4CC after the move): "Undefined instruction".

   The patching can't be avoided (the start-up needs MRS to read SVC mode;
   natively it reads USR mode and the key is wrong), so it's undone where
   it shows: the words this module's start-up code had before PreInit's
   patching are kept, and when the start-up synchronises what it
   decrypted, each chain is XORed back before that code is patched in
   turn. Only for a start-up code known by its hash (table below); nothing
   of Aemulor is in here. The body (still encrypted at PreInit) is left
   unpatched until then: a patched encrypted word would decrypt wrongly. */

struct selfread_q
{
  const char *title;
  unsigned init, size, hash;	/* the start-up code: offset, bytes, FNV-1a of its words */
  unsigned d;			/* the chain's distance */
  unsigned lo;			/* the lowest word decrypted */
  unsigned move;		/* how far the decrypted part is moved down */
  unsigned vlo;			/* where the moved part ends (not moved above) */
};

static const struct selfread_q selfread_known[] = {
  /* Aemulor Pro 2.55, Cortex-A72 build (module length &66E08) */
  { "Aemulor", 0x663B8, 0x96C, 0x37D8D4F0u, 0xC9C, 0x38, 0x38, 0x65F20 },
};

#define SELFREAD_MAX	32
static struct
{
  const struct selfread_q *q;
  unsigned base, n, repaired;
  unsigned off[SELFREAD_MAX], delta[SELFREAD_MAX];
  unsigned snap[0x400];
} sr;

static unsigned
selfread_hash (const unsigned *p, unsigned n)
{
  unsigned h = 0x811c9dc5u;
  while (n--)
    h = (h ^ *p++) * 0x01000193u;
  return h;
}

static int
selfread_title (unsigned base, unsigned len, const char *want)
{
  unsigned to = *(volatile unsigned *) (base + 16);
  if (!to || to >= len)
    return 0;
  const char *t = (const char *) (base + to);
  unsigned k = 0;
  while (want[k] && k < len - to && t[k] == want[k])
    k++;
  return !want[k] && k < len - to && t[k] <= ' ';
}

/* Service_ModulePreInit, before any patching: is it one? Keeps its
   start-up code's words. Returns the offset to patch from (the start-up
   code: the rest is still encrypted), or 0. */
static unsigned
selfread_arm (unsigned base, unsigned len)
{
  sr.q = 0;			/* (one that never got as far as its sync) */
  if (len < 0x34)
    return 0;
  unsigned init = *(volatile unsigned *) (base + 4);
  for (unsigned i = 0; i < sizeof selfread_known / sizeof *selfread_known; i++)
    {
      const struct selfread_q *q = &selfread_known[i];
      if (q->init != init || q->size > sizeof sr.snap || init + q->size > len
	  || !selfread_title (base, len, q->title)
	  || selfread_hash ((const unsigned *) (base + init), q->size / 4) != q->hash)
	continue;
      for (unsigned k = 0; k < q->size / 4; k++)
	sr.snap[k] = ((const unsigned *) (base + init))[k];
      sr.q = q, sr.base = base, sr.n = 0, sr.repaired = 0;
      return init;
    }
  return 0;
}

/* after PreInit's patching: what changed in the start-up code */
static void
selfread_record (void)
{
  const struct selfread_q *q = sr.q;
  if (!q)
    return;
  const unsigned *p = (const unsigned *) (sr.base + q->init);
  for (unsigned k = 0; k < q->size / 4; k++)
    if (p[k] != sr.snap[k])
      {
	if (sr.n == SELFREAD_MAX)
	  {
	    sr.q = 0;			/* too many: can't be this */
	    return;
	  }
	sr.off[sr.n] = q->init + 4 * k;
	sr.delta[sr.n++] = p[k] ^ sr.snap[k];
      }
  if (!sr.n)
    sr.q = 0;			/* nothing changed: nothing to undo */
}

/* sync_patch, first: 1 to leave [lo, hi) unpatched (the module while it's
   still encrypted: the kernel's own synchronisation of it after PreInit);
   at the start-up code's synchronisation of what it decrypted (by then
   the move has put the decrypted header at the module's start: a new
   init offset), the chains are put right, and that is patched as usual */
static int
selfread_sync (unsigned lo, unsigned hi)
{
  const struct selfread_q *q = sr.q;
  if (!q || hi <= sr.base || lo >= sr.base + q->init + q->size)
    return 0;
  unsigned *w = (unsigned *) sr.base;
  if (w[1] == q->init)
    return 1;					/* not decrypted yet */
  if (lo > sr.base || hi < sr.base + q->vlo - q->move)
    return 0;
  for (unsigned i = 0; i < sr.n; i++)
    for (int a = (int) sr.off[i] - (int) q->d; a >= (int) q->lo; a -= (int) q->d)
      {
	if ((unsigned) a < q->vlo)
	  w[(a - q->move) / 4] ^= sr.delta[i], sr.repaired++;
	if ((unsigned) a >= q->vlo - q->move)	/* not overwritten by the move */
	  w[a / 4] ^= sr.delta[i];
      }
  if (debug_faults)
    dbg ("fault-selfread", sr.base, sr.n, sr.repaired);
  ns.selfread++;
  sr.q = 0;
  return 0;
}
