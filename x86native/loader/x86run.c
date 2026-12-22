/* x86run: starts an x86-64 program in RISC OS (RISC OS on Linux on x86-64):
 *   x86run PROGRAM [ARGS]
 * The program is an x86-64 ELF executable (ET_DYN, linked with -pie, no
 * dynamic linker), x32 (ELF32: 64-bit code, 32-bit pointers, what the
 * x86_64-unknown-riscos toolchain builds by default) or plain 64-bit. RISC OS gives such files (executable Linux files) the
 * type &FE6, and the run type for that type runs this with the file's name.
 * This loads the program into a dynamic area, applies its relative
 * relocations, and gives control to it with NativeSupport_X86Enter: from
 * then on the host CPU runs it, and RISC OS calls it makes are run here by
 * the emulated RISC OS (qemu, linux-user/arm/cpu_loop.c).
 *
 * Copyright (c) 2026 Andrew Youll. MIT licence (see LICENSE).
 */
#include <stdint.h>
#include <stdio.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>
#include "kernel.h"
#include "swis.h"

#define X86Enter 0x5AF42
#define X86Spawn 0x5AF46
#define X86Wait 0x5AF49

/* Resume: after the SWI the native code asked for (r10 = its number: that
   is OS_CallASWI), tell qemu. Exit: remove the program's area (r0), then
   OS_Exit with r2. Both are here, not in the program's memory, so that
   removing the area doesn't take them away. */
__asm__ (
  "	.text\n	.arm\n"
  "	.global x86_resume_stub\n"
  "x86_resume_stub:\n"
  "	swi	0x6f\n"
  "	swi	0x5af44\n"
  /* In qemu's own process X86Resume doesn't return. For a Linux process it does, with the reply sent:
     on to the proxy loop for the next request */
  "	b	x86_proxy_loop\n"
  /* The proxy loop of a Linux process (the program itself runs in another process; this task is what
     RISC OS sees of it). X86Wait runs the process's next SWI request, through the stub above, or its
     end, through the exit stub below, and doesn't return then. If the process is computing and is a
     Wimp task it returns r1 = 1 and the pollword's address in r2 (r0 = 0); one that isn't returns r1 = 0 every 10 ms, and the Wimp_PollIdle here, for the pollword
     and the time alone, gives every other task the machine until the process wants a SWI run. */
  "	.global x86_proxy_loop\n"
  "x86_proxy_loop:\n"
  "	ldr	r11, =x86_proxy_id\n"
  "	ldr	r11, [r11]\n"
  "	mov	r0, r11\n"
  "	swi	0x5af49\n"
  "	cmp	r1, #0\n"		/* r1 = 0: nothing to wait on (not a Wimp task): look again, so RISC OS runs meanwhile */
  "	beq	x86_proxy_loop\n"
  "	mov	r3, r2\n"
  /* Wimp_PollIdle, for at most a centisecond: the pollword alone isn't enough. With no other task busy the Wimp sleeps in
     the machine's idle state and doesn't look at pollwords until something wakes it. The null events come every
     centisecond, so the proxy looks again then, and sooner when the Wimp does scan the pollword. */
  "	swi	0x20042\n"		/* OS_ReadMonotonicTime */
  "	add	r2, r0, #1\n"
  "	ldr	r0, =0x4ffffe\n"	/* events 1-19 masked, null events and the pollword's wanted */
  "	ldr	r1, =x86_pollblock\n"
  "	swi	0x600e1\n"		/* Wimp_PollIdle */
  "	bvc	x86_proxy_loop\n"
  "	mov	r0, #129\n"		/* it failed: wait a centisecond, not spin */
  "	mov	r1, #1\n"
  "	mov	r2, #0\n"
  "	swi	0x20006\n"
  "	b	x86_proxy_loop\n"
  "	.global x86_exit_stub\n"
  "x86_exit_stub:\n"
  "	mov	r4, r2\n"
  "	mov	r1, r0\n"
  "	mov	r0, #1\n"
  "	swi	0x20066\n"
  "	ldr	r1, =0x58454241\n"
  "	mov	r2, r4\n"
  "	mov	r0, #0\n"
  "	swi	0x11\n"
  "	.ltorg\n");
extern char x86_resume_stub[], x86_exit_stub[];
extern void x86_proxy_loop (void) __attribute__ ((noreturn));
uint32_t x86_proxy_id;			/* the process's number: the loop's */
uint32_t x86_pollblock[64];		/* the Wimp_Poll block of the loop */

typedef struct { uint8_t ident[16]; uint16_t type, machine; uint32_t version;
  uint64_t entry, phoff, shoff; uint32_t flags; uint16_t ehsize, phentsize, phnum,
  shentsize, shnum, shstrndx; } Ehdr;
typedef struct { uint32_t type, flags; uint64_t offset, vaddr, paddr, filesz, memsz, align; } Phdr;
/* the same in an ELF32 file (x32) */
typedef struct { uint8_t ident[16]; uint16_t type, machine; uint32_t version;
  uint32_t entry, phoff, shoff, flags; uint16_t ehsize, phentsize, phnum,
  shentsize, shnum, shstrndx; } Ehdr32;
typedef struct { uint32_t type, offset, vaddr, paddr, filesz, memsz, flags, align; } Phdr32;

static void
die (const char *fmt, const char *a)
{
  fprintf (stderr, "x86run: ");
  fprintf (stderr, fmt, a);
  fprintf (stderr, "\n");
  exit (1);
}

int
main (int argc, char **argv)
{
  if (argc < 2)
    die ("usage: x86run PROGRAM [ARGS]%s", "");
  FILE *f = fopen (argv[1], "rb");
  if (!f)
    die ("can't open %s", argv[1]);
  Ehdr eh;
  Phdr ph[32];
  int x32;
  {
    uint8_t raw[64];
    size_t got = fread (raw, 1, sizeof raw, f);
    if (got < 52 || memcmp (raw, "\177ELF", 4))
      die ("%s is not an ELF file", argv[1]);
    x32 = raw[4] == 1;
    if ((raw[4] != 1 && raw[4] != 2) || raw[5] != 1 || (raw[18] | raw[19] << 8) != 62)
      die ("%s is not an x86-64 program", argv[1]);
    if (x32)
      {
	Ehdr32 e32;
	memcpy (&e32, raw, sizeof e32);
	memcpy (eh.ident, e32.ident, 16);
	eh.type = e32.type; eh.machine = e32.machine; eh.entry = e32.entry;
	eh.phoff = e32.phoff; eh.phentsize = e32.phentsize; eh.phnum = e32.phnum;
      }
    else
      {
	if (got < sizeof eh)
	  die ("%s is not an ELF file", argv[1]);
	memcpy (&eh, raw, sizeof eh);
      }
  }
  if (eh.type != 3)
    die ("%s: link it with -pie (a position independent executable)", argv[1]);
  if (eh.phentsize != (x32 ? sizeof (Phdr32) : sizeof (Phdr)) || eh.phnum == 0 || eh.phnum > 32)
    die ("%s: bad program headers", argv[1]);
  if (fseek (f, (long) eh.phoff, SEEK_SET))
    die ("%s: can't read the program headers", argv[1]);
  if (x32)
    {
      Phdr32 p32[32];
      if (fread (p32, sizeof (Phdr32), eh.phnum, f) != eh.phnum)
	die ("%s: can't read the program headers", argv[1]);
      for (int i = 0; i < eh.phnum; i++)
	{
	  ph[i].type = p32[i].type; ph[i].flags = p32[i].flags; ph[i].offset = p32[i].offset;
	  ph[i].vaddr = p32[i].vaddr; ph[i].paddr = p32[i].paddr; ph[i].filesz = p32[i].filesz;
	  ph[i].memsz = p32[i].memsz; ph[i].align = p32[i].align;
	}
    }
  else if (fread (ph, sizeof (Phdr), eh.phnum, f) != eh.phnum)
    die ("%s: can't read the program headers", argv[1]);
  uint64_t span = 0;
  for (int i = 0; i < eh.phnum; i++)
    if (ph[i].type == 1 && ph[i].vaddr + ph[i].memsz > span)
      span = ph[i].vaddr + ph[i].memsz;
  if (!span || span > 0x10000000)
    die ("%s: nothing to load, or too big", argv[1]);
  uint32_t code = ((uint32_t) span + 4095) & ~4095u;
  uint32_t stack = 256 * 1024;
  /* X86Run$Linux set: the program runs as a Linux process of its own (qemu forks it), in memory
     shared with RISC OS, with its heap in the same area */
  int as_process = 0;
  {
    char b[16]; uint32_t n = 0;
    if (!_swix (0x20023, _INR (0, 4) | _OUT (2), "X86Run$Linux", b, sizeof b, 0, 0, &n) && n > 0 && n < 0x80000000u)
      as_process = 1;
  }
  uint32_t heap = as_process ? 128u << 20 : 0;
  if (as_process)
    {
      /* X86Run$Linux gives the heap's size in MB if it is a number (the default is 128) */
      char b[16]; uint32_t n = 0;
      if (!_swix (0x20023, _INR (0, 4) | _OUT (2), "X86Run$Linux", b, sizeof b - 1, 0, 0, &n) && n > 0 && n < 16)
	{
	  b[n] = 0;
	  unsigned mb = (unsigned) atoi (b);
	  if (mb >= 16 && mb <= 1024)
	    heap = mb << 20;
	}
    }
  uint32_t total = code + stack + heap;
  /* the program's dynamic area: where it lives, with its stack on top */
  int area; uint32_t base;
  _kernel_oserror *e = _swix (0x66, _INR (0, 8) | _OUT (1) | _OUT (3),
			      0, -1, total, -1, 0x80, total, 0, 0, "x86-64 program", &area, &base);
  if (e)
    die ("can't make memory for the program: %s", e->errmess);
  for (int i = 0; i < eh.phnum; i++)
    if (ph[i].type == 1)
      {
	if (fseek (f, (long) ph[i].offset, SEEK_SET)
	    || fread ((void *) (base + (uint32_t) ph[i].vaddr), 1, (size_t) ph[i].filesz, f) != ph[i].filesz)
	  die ("%s: can't read it", argv[1]);
	memset ((void *) (base + (uint32_t) ph[i].vaddr + (uint32_t) ph[i].filesz), 0,
		(size_t) (ph[i].memsz - ph[i].filesz));
      }
  fclose (f);
  /* its relative relocations (what -pie leaves: pointers in its data) */
  for (int i = 0; i < eh.phnum; i++)
    if (ph[i].type == 2)
      {
	uint64_t rela = 0, relasz = 0;
	if (x32)
	  {
	    uint32_t *dyn = (uint32_t *) (base + (uint32_t) ph[i].vaddr);
	    for (; dyn[0]; dyn += 2)
	      {
		if (dyn[0] == 7) rela = dyn[1];
		if (dyn[0] == 8) relasz = dyn[1];
	      }
	    for (uint64_t k = 0; k < relasz; k += 12)	/* Elf32_Rela: offset, info, addend */
	      {
		uint32_t *r = (uint32_t *) (base + (uint32_t) rela + (uint32_t) k);
		uint32_t type = r[1] & 0xff;
		if (type == 0)
		  continue;
		if (type != 8)
		  die ("%s: a relocation type that isn't supported (link with -static-pie -nostdlib)", argv[1]);
		*(uint32_t *) (base + r[0]) = base + r[2];
	      }
	    continue;
	  }
	uint64_t *dyn = (uint64_t *) (base + (uint32_t) ph[i].vaddr);
	for (; dyn[0]; dyn += 2)
	  {
	    if (dyn[0] == 7) rela = dyn[1];
	    if (dyn[0] == 8) relasz = dyn[1];
	  }
	for (uint64_t k = 0; k < relasz; k += 24)
	  {
	    uint64_t *r = (uint64_t *) (base + (uint32_t) rela + (uint32_t) k);
	    uint32_t type = (uint32_t) r[1];
	    if (type == 0)
	      continue;
	    if (type != 8)
	      die ("%s: a relocation type that isn't supported (link with -static-pie -nostdlib)", argv[1]);
	    uint32_t *w = (uint32_t *) (base + (uint32_t) r[0]);
	    w[0] = base + (uint32_t) r[2];
	    w[1] = 0;
	  }
      }
  /* Hand the standard input and output over. This program is a UnixLib one, so its start-up has
     already opened any redirection on the command line (> file, 2> file, < file); the program
     parses the same command line and opens them itself, which RISC OS refuses while this one
     still has them open. Close them here (flushing first). */
  fflush (NULL);
  close (0);
  close (1);
  close (2);
  if (as_process)
    {
      uint32_t id = 0;
      e = _swix (X86Spawn, _INR (0, 9) | _OUT (0), base + (uint32_t) eh.entry, base + code, stack,
		 x86_resume_stub, base, code, area, x86_exit_stub, argv[1], heap, &id);
      if (!e && id)
	{
	  x86_proxy_id = id;
	  x86_proxy_loop ();		/* the process runs: this is its proxy, until it ends */
	}
      die ("can't run the program as a Linux process%s", e ? "" : " (X86Spawn failed)");
    }
  else
    e = _swix (X86Enter, _INR (0, 7) | _OUT (0), base + (uint32_t) eh.entry, base + code, stack,
	       x86_resume_stub, base, code, area, x86_exit_stub, &area);
  /* only comes back if it couldn't */
  die ("this machine can't run x86-64 programs natively (it needs RISC OS on Linux on x86-64, with the guest at its own addresses)%s", "");
  return 1;
}
