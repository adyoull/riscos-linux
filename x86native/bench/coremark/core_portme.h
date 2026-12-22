/* core_portme.h: CoreMark's port layer for three builds of the same benchmark
   (the benchmark's other files are EEMBC's, unchanged):
     CM_ARM    an ARM RISC OS program (UnixLib), emulated by RISC OS on Linux
     CM_X86    an x86-64 RISC OS program: no C library, RISC OS through rox.h
     CM_LINUX  a Linux program on the host
   and CM_GUI with CM_ARM or CM_X86: the same, but run from a Wimp window (bench/gui.c)
   The clock is RISC OS's centisecond timer (OS_ReadMonotonicTime) in the first two,
   and CLOCK_MONOTONIC (milliseconds) on Linux. */
#ifndef CORE_PORTME_H
#define CORE_PORTME_H

/* CM_GUI: the output goes to cm_out (the window), through ee_printf here */
#if defined (CM_X86)
#define HAS_STDIO 0
#else
#define HAS_STDIO 1
#endif
#if defined (CM_X86) || defined (CM_GUI)
#define HAS_PRINTF 0
#else
#define HAS_PRINTF 1
#endif
#define HAS_FLOAT 1
#define HAS_TIME_H 0
#define USE_CLOCK 0

#if defined (CM_X86)
typedef unsigned long ee_ptr_int;		/* 64-bit pointers (the program's 32-bit addresses, widened) */
typedef unsigned long ee_size_t;
#define NULL ((void *) 0)
#else
#include <stddef.h>
#include <stdint.h>
typedef uintptr_t ee_ptr_int;
typedef size_t ee_size_t;
#endif
typedef signed short ee_s16;
typedef unsigned short ee_u16;
typedef signed int ee_s32;
typedef double ee_f32;
typedef unsigned char ee_u8;
typedef unsigned int ee_u32;
#define align_mem(x) (void *) (4 + (((ee_ptr_int) (x) - 1) & ~3))

typedef ee_u32 CORE_TICKS;
#define CORETIMETYPE ee_u32

#ifndef COMPILER_VERSION
#ifdef __GNUC__
#define COMPILER_VERSION "GCC" __VERSION__
#else
#define COMPILER_VERSION "unknown"
#endif
#endif
#ifndef COMPILER_FLAGS
#define COMPILER_FLAGS FLAGS_STR
#endif
#define MEM_LOCATION "STATIC"

#define SEED_METHOD SEED_VOLATILE
#define MEM_METHOD MEM_STATIC
#define MULTITHREAD 1
#define USE_PTHREAD 0
#define USE_FORK 0
#define USE_SOCKET 0
#if defined (CM_X86)
#define MAIN_HAS_NOARGC 1
#else
#define MAIN_HAS_NOARGC 0
#endif
#define MAIN_HAS_NORETURN 0

extern ee_u32 default_num_contexts;
typedef struct CORE_PORTABLE_S { ee_u8 portable_id; } core_portable;
void portable_init (core_portable *p, int *argc, char *argv[]);
void portable_fini (core_portable *p);

#if !defined(PROFILE_RUN) && !defined(PERFORMANCE_RUN) && !defined(VALIDATION_RUN)
#if (TOTAL_DATA_SIZE==1200)
#define PROFILE_RUN 1
#elif (TOTAL_DATA_SIZE==2000)
#define PERFORMANCE_RUN 1
#else
#define VALIDATION_RUN 1
#endif
#endif

#if !HAS_PRINTF
int ee_printf (const char *fmt, ...);
#endif
#endif
