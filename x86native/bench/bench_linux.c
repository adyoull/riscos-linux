/* The benchmark as a Linux program on the host: no RISC OS, no emulation. */
#include <stdio.h>
#include <time.h>
#include "../bench/bench.h"

static uint32_t
now_ms (void)
{
  struct timespec t;
  clock_gettime (CLOCK_MONOTONIC, &t);
  return (uint32_t) (t.tv_sec * 1000 + t.tv_nsec / 1000000);
}

static void
report (const char *name, uint32_t ms, uint64_t check)
{
  printf ("BENCH %s %u %llu\n", name, (unsigned) ms, (unsigned long long) check);
}

int
main (void)
{
  bench_all (now_ms, report);
  return 0;
}
