/*
 * psxpc.h: services of the PC platform layer that have no PsyQ
 * equivalent. Only PLATFORM_PC code in the decomp includes it.
 */
#ifndef PSXPC_H
#define PSXPC_H

#include "psxapi.h"

PSX_DECLS_BEGIN

/* The host: runs `game` with interrupts, input, sound and the window. */
PSXAPI int psx_main(int argc, char **argv, void (*game)(void), void *image);

/* Writes to nucleardawn.log (and the debugger). */
PSXAPI void psx_log(const char *fmt, ...);
/* An error there is no going on from: shows it and quits. */
PSXAPI void psx_fatal(const char *fmt, ...);

/* The PS1 system clock divided by 8 (4.2336 MHz) since start: what root
 * counter 2 counts, without its 16-bit limit. */
PSXAPI unsigned int psx_clock8(void);

/* Copies `size` bytes at `offset` of the disc file `name` (e.g.
 * "SLUS_006.43;1") into `dst`. Returns 0 if it cannot. */
PSXAPI int psx_read_disc_file(const char *name, unsigned int offset, void *dst, unsigned int size);

/* The game's block of sound registers (spu_regs.c), a part of its memory. */
PSXAPI void psx_spu_attach(void *registers);

/* Games on more than one disc: changes to the one that has the file `name`, asking the player for
 * its image if it is not found. 1: it changed, 0: it was that one already. */
PSXAPI int psx_insert_disc(const char *name);
/* Forgets the callbacks and what the drive, the decoder and the pads were doing: the program starts again. */
PSXAPI void psx_restart(void);
/* Gives what changed in them to the sound chip. */
PSXAPI void psx_spu_sync(void);
PSXAPI void psx_spu_transfer(int to_game, void *ram, unsigned int size, unsigned int addr);

/* Hor+ (display=horplus): the width of the picture of a 3D view, 320 without it, and where its two buffers are. */
PSXAPI int psx_wide_width(void);
PSXAPI void psx_wide_buffer(int i, int *x, int *y); /* and a third one with 60 pictures a second */

/* 60 pictures a second (tween.c). These do nothing without them. */
PSXAPI int psx_tween_on(void);
/* the program's memory, and the PS1's scratchpad in it */
PSXAPI void psx_tween_memory(const void *image, unsigned int size, const void *scratch);
/* Around the making of a step's picture. */
PSXAPI void psx_tween_begin(void);
PSXAPI void psx_tween_end(void);
/* What comes is not what was there before: no picture between the two. */
PSXAPI void psx_tween_stop(void);
/* The camera from here on: a MATRIX, and its place. */
PSXAPI void psx_tween_view(const void *matrix, const long *place);
/* A task (or a thing) is about to draw. */
PSXAPI void psx_tween_task(const void *task);
/* One was made. */
PSXAPI void psx_tween_new(const void *task);
/* The game put a corner on the screen by itself, as far as the sky; h: the projection's. */
PSXAPI void psx_tween_far(unsigned int xy, int h);
/* The link of a primitive that goes into an ordering table. */
PSXAPI unsigned int psx_tween_link(const void *prim);
/* Around what the game does to show a picture and draw the next (PutDispEnv, PutDrawEnv, DrawOTag), made
 * for its two buffers: they go to three others. own: 0: they do not, for a screen that draws in the
 * PS1's by itself; between: there is one more between the last and this. */
PSXAPI void psx_pictures_begin(int own, int between);
PSXAPI void psx_pictures_end(void);
/* The next one covers all of its area, but the one in between may see past the end of what was made for it. */
PSXAPI void psx_pictures_cover(void);
/* The game draws over the one that is on the screen: the one in between does not come. */
PSXAPI void psx_pictures_over(void);

/* The number after `key=` in nucleardawn.ini, or `fallback`. */
PSXAPI int psx_setting(const char *key, int fallback);

/* For each frame of a stage: Escape pauses there (pad.c). */
PSXAPI void psx_playing(void);
/* For each frame of the main menu: Escape twice closes the game. Whether it
 * waits for the second time. */
PSXAPI int psx_menu_quit(void);
/* Whether the key for the map, which the PS1's controller has no button for, was just pressed. Once for each time. */
PSXAPI int psx_map_pressed(void);
/* The same for the key that reloads the weapon. */
PSXAPI int psx_reload_pressed(void);
/* The one that turns to an enemy. 0: it is not held, 1: it is, 2: it was just pressed. */
PSXAPI int psx_target_held(void);
/* Whether a key that skips the logos at the start is held, or was just pressed. */
PSXAPI int psx_skip_pressed(void);
/* How far the mouse went since the last call, in its own steps. Returns whether it did. */
PSXAPI int psx_mouse_moved(int *dx, int *dy);
/* full_load=1: the disc is as slow as the PS1's, so loading takes as long. */
PSXAPI int psx_full_load(void);
/* Stable geometry (exact.c): the exact position and depth of a projected
 * vertex, kept beside its packed 16-bit x, y (`word`). */
typedef struct PsxExact
{
    float x, y, z; /* screen position as the GTE has it, and depth: negative behind the camera, never 0 */
    unsigned int word;
    int scale; /* of the depth: 1 + the shift that makes it the level's, or 0 for what has a place of its own */
    int ok;
} PsxExact;
/* The scale (PsxExact) of what is projected from now on. */
PSXAPI void psx_exact_scale(int scale);
#define PSX_EXACT_BEHIND 32 /* added for what whatever is nearer hides, even if only by a little */
#define PSX_EXACT_FIXED 64 /* added for what holds still, where only what lies in the plane of something nearer may be over it */
#define PSX_EXACT_TILES 31 /* instead: a texture of squares whose last texel is given, not the one after: they are as wide in any size */
#define PSX_EXACT_BODY (PSX_EXACT_BEHIND + 1) /* somebody's: the nearest of it is seen, and its quads do not bend */
#define PSX_EXACT_WORLD 4 /* of what is no model: the level's own units, 8 for one of depth */
/* A projected word was stored at p, or read from it. */
PSXAPI void psx_exact_store(const void *p, unsigned int word, const PsxExact *e);
PSXAPI int psx_exact_load(const void *p, unsigned int word, PsxExact *e);
/* *dst was copied from *src. */
PSXAPI void psx_exact_copy(const void *dst, const void *src);
/* *dst is *src moved by whole pixels. */
PSXAPI void psx_exact_moved(const void *dst, const void *src);
/* The same, and what was meant is dx, dy. */
PSXAPI void psx_exact_moved_by(const void *dst, const void *src, float dx, float dy);
/* gte_ldsxy3 of the words at a, b and c. */
PSXAPI void psx_exact_ldsxy3(const void *a, const void *b, const void *c);
/* The translation just loaded is matrix m * vector v / 4096: keeps what the
 * division dropped, up to a unit, which would open cracks between models. */
PSXAPI void psx_exact_ldtr(const void *m, const void *v);
/* The depth of the one at p, which a register of the GTE cannot hold past 65535; 0 without one. */
PSXAPI float psx_exact_depth(const void *p);
/* Whether the word at p has an exact position. */
PSXAPI int psx_exact_has(const void *p);
/* For the pictures between two of the game's steps (60 FPS). To the
 * translation loaded: a fraction of a unit, in 4096ths. */
PSXAPI void psx_exact_addtr(float x, float y, float z);
/* The translation was stored at t, three words: when it is loaded from there, it has its fractions again. */
PSXAPI void psx_exact_keep_tr(const void *t);
/* The translation loaded was moved by the one at t, which may have fractions of the same kind. */
PSXAPI void psx_exact_moved_tr(const void *t);
/* gte_ldtr, of the translation that there was and a move: its fractions stay. */
PSXAPI void psx_exact_movetr(long x, long y, long z);
/* The camera's angles are whole numbers. fine, 3 * 3, turns what is seen from it by what they are short
 * of. NULL: by nothing. psx_tween_view comes after it. */
PSXAPI void psx_exact_turn(const double *fine);
/* What the camera's move does to a place on the screen whose depth is known:
 * m * (its place from the camera) + t. x, y and h: the projection's. */
typedef struct PsxMove
{
    float m[3][3], t[3];
    float x, y, h;
} PsxMove;
/* Copies a primitive's `len` words, moved (0: not), for a buffer dx, dy away. */
PSXAPI void psx_move_prim(unsigned int *dst, const unsigned int *src, int len, const PsxMove *move, int dx, int dy);
/* The same, for a sprite or a polygon (others are only copied), moved by part of a pixel; dst may be src. */
PSXAPI void psx_shift_prim(unsigned int *dst, const unsigned int *src, int len, float dx, float dy, float z);
/* A texture that moves by itself: rows of VRAM that go up and come in again below, a whole number of
 * them a step. x, y, w, h: where; back: how many rows it is ahead of its true place at the
 * end of the step; moved: how many it truly went in it. */
typedef struct PsxScroll
{
    short x, y, w, h;
    float back, moved;
} PsxScroll;
PSXAPI void psx_scrolls(const PsxScroll *list, int count); /* those of the next step to show */
PSXAPI void psx_scroll_at(float at); /* the next psx_show: how far it is from the step before (0) to this one (1) */
/* PutDrawEnv, PutDispEnv and DrawOTag, on another thread: until the next call,
 * or DrawOTag, the list must stay as it is. step: it is a step's own picture,
 * and not one in between. */
PSXAPI void psx_show(void *draw, void *display, unsigned long *ot, int step);
/* Waits until what psx_show draws is done. */
PSXAPI void psx_draw_finish(void);
PSXAPI int psx_exact_enabled(void); /* is stable geometry on? */
PSXAPI void psx_exact_move(PsxExact *e, unsigned int was, unsigned int now);
/* The GTE's SXY register r (12 to 14) was read, or written. */
PSXAPI void psx_exact_mfc2(int r, PsxExact *e);
PSXAPI void psx_exact_mtc2(int r, const PsxExact *e);
/* SXY2 is the middle of the edge between the vertices stored at a and b. */
PSXAPI void psx_exact_middle(const void *a, const void *b);

PSX_DECLS_END

#endif /* PSXPC_H */
