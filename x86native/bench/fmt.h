/* fmt.h: a small printf for programs with no C library (and so the same text on
   all builds): %s %c %d %u %x, a width, the 0 and - flags, the l modifier, and %f
   (six decimals). Returns the length written; the result is always terminated. */
#ifndef BENCH_FMT_H
#define BENCH_FMT_H

typedef __builtin_va_list fmt_va;

struct fmt_out { char *p; int n, len; };

static inline void
fmt_c (struct fmt_out *o, char c)
{
  if (o->len + 1 < o->n)
    o->p[o->len] = c;
  o->len++;
}

static inline void
fmt_num (struct fmt_out *o, unsigned long long v, unsigned base, int width, char pad, int left)
{
  char t[24]; int n = 0;
  do { t[n++] = "0123456789abcdef"[v % base]; v /= base; } while (v);
  if (!left)
    for (int i = n; i < width; i++) fmt_c (o, pad);
  while (n) fmt_c (o, t[--n]);
}

static inline int
fmt_v (char *buf, int n, const char *f, fmt_va ap)
{
  struct fmt_out o = { buf, n, 0 };
  for (; *f; f++)
    {
      if (*f != '%') { fmt_c (&o, *f); continue; }
      f++;
      char pad = ' '; int width = 0, lng = 0, left = 0;
      for (;; f++)
	{
	  if (*f == '0') pad = '0';
	  else if (*f == '-') left = 1;
	  else break;
	}
      while (*f >= '0' && *f <= '9') width = width * 10 + (*f++ - '0');
      while (*f == 'l') { lng++; f++; }	/* l is long, ll is 64 bits (long is 32 on ARM) */
      int start = o.len;
      switch (*f)
	{
	case 's': { const char *s = __builtin_va_arg (ap, const char *); while (*s) fmt_c (&o, *s++); break; }
	case 'c': fmt_c (&o, (char) __builtin_va_arg (ap, int)); break;
	case 'd': { long long v = lng > 1 ? __builtin_va_arg (ap, long long) : lng ? __builtin_va_arg (ap, long) : __builtin_va_arg (ap, int);
		    if (v < 0) { fmt_c (&o, '-'); v = -v; }
		    fmt_num (&o, (unsigned long long) v, 10, left ? 0 : width, pad, left); break; }
	case 'u': fmt_num (&o, lng > 1 ? __builtin_va_arg (ap, unsigned long long) : lng ? __builtin_va_arg (ap, unsigned long) : __builtin_va_arg (ap, unsigned), 10, left ? 0 : width, pad, left); break;
	case 'x': fmt_num (&o, lng > 1 ? __builtin_va_arg (ap, unsigned long long) : lng ? __builtin_va_arg (ap, unsigned long) : __builtin_va_arg (ap, unsigned), 16, left ? 0 : width, pad, left); break;
	case 'f': { double v = __builtin_va_arg (ap, double);
		    if (v < 0) { fmt_c (&o, '-'); v = -v; }
		    unsigned long long ip = (unsigned long long) v; double fp = v - (double) ip;
		    fmt_num (&o, ip, 10, 0, ' ', 0); fmt_c (&o, '.');
		    for (int i = 0; i < 6; i++) { fp *= 10; int d = (int) fp; fmt_c (&o, (char) ('0' + d)); fp -= d; }
		    break; }
	case '%': fmt_c (&o, '%'); break;
	default: fmt_c (&o, '?'); break;
	}
      if (left)
	while (o.len - start < width) fmt_c (&o, ' ');
    }
  if (n > 0)
    buf[o.len < n ? o.len : n - 1] = 0;
  return o.len;
}

static inline int
fmt_f (char *buf, int n, const char *f, ...)
{
  fmt_va ap;
  __builtin_va_start (ap, f);
  int r = fmt_v (buf, n, f, ap);
  __builtin_va_end (ap);
  return r;
}
#endif
