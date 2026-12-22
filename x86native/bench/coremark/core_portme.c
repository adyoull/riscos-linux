/* core_portme.c: see core_portme.h */
#include "coremark.h"
#include "core_portme.h"

#if defined (CM_X86)
#include "rox.h"
#elif defined (CM_ARM)
#include "kernel.h"
#include "swis.h"
#else
#include <time.h>
#endif

#if VALIDATION_RUN
volatile ee_s32 seed1_volatile = 0x3415;
volatile ee_s32 seed2_volatile = 0x3415;
volatile ee_s32 seed3_volatile = 0x66;
#endif
#if PERFORMANCE_RUN
volatile ee_s32 seed1_volatile = 0x0;
volatile ee_s32 seed2_volatile = 0x0;
volatile ee_s32 seed3_volatile = 0x66;
#endif
#if PROFILE_RUN
volatile ee_s32 seed1_volatile = 0x8;
volatile ee_s32 seed2_volatile = 0x8;
volatile ee_s32 seed3_volatile = 0x8;
#endif
volatile ee_s32 seed4_volatile = ITERATIONS;
volatile ee_s32 seed5_volatile = 0;

/* the clock: ticks, EE_TICKS_PER_SEC of them a second */
#if defined (CM_X86)
static CORETIMETYPE
clock_now (void)
{
  uint32_t r[10] = { 0 };
  rox_swi (OS_ReadMonotonicTime, r);
  return r[0];
}
#define EE_TICKS_PER_SEC 100
#elif defined (CM_ARM)
static CORETIMETYPE
clock_now (void)
{
  int cs;
  _swix (OS_ReadMonotonicTime, _OUT (0), &cs);
  return (CORETIMETYPE) cs;
}
#define EE_TICKS_PER_SEC 100
#else
static CORETIMETYPE
clock_now (void)
{
  struct timespec t;
  clock_gettime (CLOCK_MONOTONIC, &t);
  return (CORETIMETYPE) (t.tv_sec * 1000 + t.tv_nsec / 1000000);
}
#define EE_TICKS_PER_SEC 1000
#endif

static CORETIMETYPE start_time_val, stop_time_val;
void start_time (void) { start_time_val = clock_now (); }
void stop_time (void) { stop_time_val = clock_now (); }
CORE_TICKS get_time (void) { return (CORE_TICKS) (stop_time_val - start_time_val); }
secs_ret time_in_secs (CORE_TICKS ticks) { return ((secs_ret) ticks) / (secs_ret) EE_TICKS_PER_SEC; }

ee_u32 default_num_contexts = 1;

void
portable_init (core_portable *p, int *argc, char *argv[])
{
  (void) argc; (void) argv;
  if (sizeof (ee_ptr_int) != sizeof (ee_u8 *))
    ee_printf ("ERROR! Please define ee_ptr_int to a type that holds a pointer!\n");
  if (sizeof (ee_u32) != 4)
    ee_printf ("ERROR! Please define ee_u32 to a 32b unsigned type!\n");
  p->portable_id = 1;
}

void portable_fini (core_portable *p) { p->portable_id = 0; }

#if defined (CM_X86)
/* no C library: the few things the compiler may call */
#define NOPAT __attribute__ ((optimize ("no-tree-loop-distribute-patterns")))
NOPAT void *memset (void *d, int c, unsigned long n) { unsigned char *p = d; while (n--) *p++ = (unsigned char) c; return d; }
NOPAT void *memcpy (void *d, const void *s, unsigned long n) { unsigned char *p = d; const unsigned char *q = s; while (n--) *p++ = *q++; return d; }
#endif

#if !HAS_PRINTF
/* ee_printf, with the one formatter all the builds share (bench/fmt.h) */
#include "fmt.h"
extern void cm_out (const char *text);
int
ee_printf (const char *f, ...)
{
  char b[512];
  fmt_va ap;
  __builtin_va_start (ap, f);
  int n = fmt_v (b, sizeof b, f, ap);
  __builtin_va_end (ap);
  cm_out (b);
  return n;
}
#if defined (CM_X86) && !defined (CM_GUI)
/* a console program: text to the screen (RISC OS wants CR LF) */
void
cm_out (const char *s)
{
  char t[2] = { 0, 0 };
  for (; *s; s++)
    {
      if (*s == '\n') rox_write0 ("\r");
      t[0] = *s;
      rox_write0 (t);
    }
}
#endif
#endif
