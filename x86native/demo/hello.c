/* hello: a whole RISC OS program in x86-64 machine code. Prints, calls the
   operating system, computes something, and exits with a status. */
#include "rox.h"

static void
put_uint (char *out, uint64_t v)
{
  char t[24]; int n = 0;
  do { t[n++] = '0' + v % 10; v /= 10; } while (v);
  while (n) *out++ = t[--n];
  *out = 0;
}

int
main (void)
{
  char line[64];
  rox_write0 ("Hello from x86-64, running natively in RISC OS\r\n");
  /* a call that gives something back: the monotonic time in centiseconds */
  uint32_t r[10] = { 0 };
  rox_swi (OS_ReadMonotonicTime, r);
  rox_write0 ("OS_ReadMonotonicTime says ");
  put_uint (line, r[0]);
  rox_write0 (line);
  rox_write0 ("\r\n");
  /* real work on the host CPU: the sum of the first 200 million squares, mod 2^64 */
  uint64_t sum = 0;
  for (uint64_t i = 1; i <= 200000000ull; i++)
    sum += i * i;
  rox_write0 ("sum of squares: ");
  put_uint (line, sum);
  rox_write0 (line);
  rox_write0 ("\r\n");
  uint32_t r2[10] = { 0 };
  rox_swi (OS_ReadMonotonicTime, r2);
  rox_write0 ("centiseconds taken: ");
  put_uint (line, r2[0] - r[0]);
  rox_write0 (line);
  rox_write0 ("\r\n");
  return 0;
}
