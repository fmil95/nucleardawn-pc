/*
 * nd_pc.h: forced into every game source of the PC build (CMakeLists.txt).
 *
 * The PS1 game used fixed addresses for a few things; each has a native object
 * here instead, and the decomp's PSX_ macros turn the addresses that its code is
 * written with into places in them:
 *  - what the program of one disc leaves for the other's, at 0x80010000;
 *  - the heap, from 0x8013B000 on;
 *  - the memory of the overlays, where the game puts pictures, movies and primitives
 *    when it needs none of the code there: from 0x800EB000 on;
 *  - the scratchpad, 1 KB of fast RAM used for temporaries;
 *  - the hardware registers, of which only the sound chip's do something
 *    (port/src/psx/spu_regs.c).
 * The overlays' own code and data are linked in, all of them: port/tools/link.py
 * binds what they and the main program call each other by address.
 */
#ifndef ND_PC_H
#define ND_PC_H

#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include "include_asm.h"
#define INCLUDE_ASM_H /* the decomp's own include_asm.h stays out */
#include "psxapi.h"
#include <kernel.h>
#include <libapi.h>
#include <libds.h>
#include <libetc.h>
#include <libgpu.h>
#include <libgte.h>
#include <libpad.h>
#include <libpress.h>
#include <rand.h>

/* names of the C runtime's that the game declares in its own way */
#define exit    psx_exit
#define printf  psx_printf
#define sprintf psx_sprintf
#define rand    psx_rand
#define srand   psx_srand

#define ND_LOW_RAM_SIZE 0x2100 /* 0x80010000 up to the program */
#define ND_HEAP_SIZE    0x200000 /* 0xC3000 on the PS1 */
#define ND_WORK_START   0x800EB000u
#define ND_WORK_SIZE    0x60000 /* 0x50000 on the PS1, up to the heap */

#ifdef __cplusplus
extern "C" {
#endif
void nd_overlay_load(int slot); /* nd_glue.cpp */
void nd_change_disc(int disc);  /* main.cpp */
int psx_insert_disc(const char* name);
int psx_printf(const char* format, ...);
int psx_sprintf(char* to, const char* format, ...);
/* kernel.h's table of tables: only looked at, by code that nothing calls */
typedef struct ToT
{
    unsigned long* head;
    long size;
} ToT;
extern __declspec(align(16)) unsigned char nd_low_ram[ND_LOW_RAM_SIZE];
extern __declspec(align(16)) unsigned char nd_heap[ND_HEAP_SIZE];
extern __declspec(align(256)) unsigned char nd_work[ND_WORK_SIZE];
extern __declspec(align(16)) unsigned char nd_scratchpad[0x400];
extern __declspec(align(16)) unsigned char nd_io[0x2000];
#ifdef __cplusplus
}
#endif

#define PSX_LOW_RAM(addr) ((unsigned int)&nd_low_ram[(addr) - 0x80010000u])
#define PSX_WORK(addr)    ((unsigned int)&nd_work[(addr) - ND_WORK_START])
#define PSX_SPAD(addr)    ((unsigned int)&nd_scratchpad[(addr) - 0x1F800000u])
#define PSX_IO(addr)      ((unsigned int)&nd_io[(addr) - 0x1F801000u])

/* Hor+ (wide.c): places at the edges of the picture, relative to its middle */
#ifdef __cplusplus
extern "C" {
#endif
extern int nd_side, nd_wide, nd_wide_next, nd_seen_more;
extern int nd_turning; /* the main menu's picture was drawn, which turns: it has 60 pictures a second too */
extern int nd_logo; /* the movie is the one at the start, which more keys skip */
extern int nd_movie; /* a movie is on, which draws in the PS1's buffers by itself */
void nd_wide_start(void);
void nd_wide_set(int on);
void nd_wide_place(int n, short *x, short *y);
void nd_wide_area(int n, RECT *area);
int nd_wide_edge(int min, int max);
void nd_exact_place(int x, int y, int z); /* stable.c */
/* What the camera's angles, whole numbers, are short of. */
extern double nd_turn_rest[3];
extern const short* nd_view_angles; /* those of the next view or panorama, or NULL: nd_turn_rest is not of its angles */
/* What is projected from now on is turned by it. m: the matrix made of the angles, from the level to the camera. */
void nd_turn_view(const MATRIX* m);
/* the same for a panorama that is itself turned by back, until the end of it */
void nd_turn_panorama(const MATRIX* m, const short* angles, const short* back);
void nd_turn_panorama_end(void);
/* ratan2, and what it is short of */
long nd_ratan2(long y, long x, double* rest);
#ifdef __cplusplus
}
#endif
#define WIDE_X(x)   ((x) < 0 ? (x) - nd_side : (x) + nd_side)
#define WIDE_XY(xy) ((((unsigned int)(xy)) & 0xFFFF0000u) | (WIDE_X((short)(xy)) & 0xFFFF))
#define WIDE_W(w)   ((w) + 2 * nd_side)
/* how far out of the picture is still drawn: the one half a step back sees some of it */
#define SEEN_MORE   nd_seen_more
/* the same for what is only at a side, and is in the screens that are 320 wide too */
#define SIDE_X(x)   (nd_wide ? WIDE_X(x) : (x))
/* how near the camera turns to the ends (min, max) of what is drawn around a room */
#define YAW_EDGE(min, max) nd_wide_edge(min, max)
/* Stable 3D: a corner that the GTE made was copied, its exact place goes along (exact.c) */
#define KEEP_XY(to, from) psx_exact_copy(&(to), &(from))

/* 60 FPS: what goes into an ordering table is known by who puts it there (tween.c) */
#undef addPrim
#define addPrim(ot, p) (((P_TAG*)(p))->addr = getaddr(ot)), (((P_TAG*)(ot))->addr = psx_tween_link(p))
#define IS_OFFSET(value)  ((unsigned int)(value) < 0x400000u) /* the program begins there */

#define __attribute__(x)

/* The compiler of the PS1 wrote every inline function that a source has below its classes
 * into its object, and other sources call them. link.py sorts out those in many objects. */
#define inline

/* The decomp has the names of these two the other way round: at 0x8002B288, its EnterCriticalSection,
 * is the system call that lets the interrupts in. */
#include <libapi.h>
#include <psxpc.h>
#ifdef __cplusplus
inline int nd_interrupts_off() { return EnterCriticalSection(); }
inline void nd_interrupts_on() { ExitCriticalSection(); }
#else
static __inline int nd_interrupts_off(void) { return EnterCriticalSection(); }
static __inline void nd_interrupts_on(void) { ExitCriticalSection(); }
#endif
#define EnterCriticalSection nd_interrupts_on
#define ExitCriticalSection nd_interrupts_off

#endif
