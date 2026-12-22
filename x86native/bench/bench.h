/* The benchmark's work, the same code in all three builds (ARM RISC OS,
   x86-64 RISC OS, and Linux on the host). No C library: each build gives it a
   clock (milliseconds) and a way to report. Every kernel returns a checksum,
   which must be the same everywhere (the speed means nothing otherwise).
   Integer kernels, and one in doubles (a plain sequence of operations,
   compiled with -ffp-contract=off, so the answer is the same on every CPU). */
#ifndef BENCH_H
#define BENCH_H
#include <stdint.h>

typedef uint32_t (*bench_clock) (void);			/* milliseconds */
typedef void (*bench_report) (const char *name, uint32_t ms, uint64_t check);

#define NOINLINE __attribute__ ((noinline))

/* 1: a chain of dependent 32-bit operations */
static NOINLINE uint64_t
k_xorshift (void)
{
  uint32_t x = 2463534242u; uint64_t sum = 0;
  for (uint32_t i = 0; i < 200000000u; i++)
    {
      x ^= x << 13; x ^= x >> 17; x ^= x << 5;
      sum += x;
    }
  return sum;
}

/* 2: sieve of Eratosthenes to 4 million (memory), 40 times */
#define SIEVE_N 4000000
static uint8_t sieve[SIEVE_N + 1];
static NOINLINE uint64_t
k_sieve (void)
{
  uint32_t count = 0;
  for (int round = 0; round < 40; round++)
    {
      for (uint32_t i = 0; i <= SIEVE_N; i++) sieve[i] = 1;
      for (uint32_t i = 2; (uint64_t) i * i <= SIEVE_N; i++)
	if (sieve[i])
	  for (uint32_t j = i * i; j <= SIEVE_N; j += i) sieve[j] = 0;
      count = 0;
      for (uint32_t i = 2; i <= SIEVE_N; i++) count += sieve[i];
    }
  return count;			/* 283146 */
}

/* 3: 256 x 256 matrix product, 32-bit integers, 16 times */
#define MN 256
static int32_t ma[MN][MN], mb[MN][MN], mc[MN][MN];
static NOINLINE uint64_t
k_matmul (void)
{
  for (int i = 0; i < MN; i++)
    for (int j = 0; j < MN; j++)
      { ma[i][j] = (i * 7 + j * 3) % 101 - 50; mb[i][j] = (i * 5 + j * 11) % 103 - 51; }
  for (int round = 0; round < 16; round++)
    for (int i = 0; i < MN; i++)
      for (int j = 0; j < MN; j++)
	{
	  int32_t s = 0;
	  for (int k = 0; k < MN; k++) s += ma[i][k] * mb[k][j];
	  mc[i][j] = s;
	}
  uint64_t sum = 0;
  for (int i = 0; i < MN; i++)
    for (int j = 0; j < MN; j++) sum = sum * 31 + (uint32_t) mc[i][j];
  return sum;
}

/* 4: doubles: pi from the Leibniz series, 100 million terms (adds, divides) */
static NOINLINE uint64_t
k_pi (void)
{
  double s = 0.0, sign = 1.0;
  for (uint32_t i = 0; i < 100000000u; i++)
    {
      s += sign / (double) (2 * i + 1);
      sign = -sign;
    }
  return (uint64_t) (s * 4.0 * 1e9);	/* about 3141592643 */
}

static inline void
bench_all (bench_clock now, bench_report report)
{
  static const struct { const char *name; uint64_t (*fn) (void); } k[] = {
    { "xorshift", k_xorshift }, { "sieve", k_sieve },
    { "matmul", k_matmul }, { "pi-double", k_pi },
  };
  for (unsigned n = 0; n < sizeof k / sizeof k[0]; n++)
    {
      uint32_t t0 = now ();
      uint64_t c = k[n].fn ();
      report (k[n].name, now () - t0, c);
    }
}
#endif
