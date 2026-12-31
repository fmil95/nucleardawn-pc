/*
 * stable.c: Stable 3D. psx.dll keeps the exact place of each corner that the GTE
 * projects (exact.c), and the game's code takes it along where it copies one
 * (KEEP_XY in nd_pc.h). What is here is for what the game itself rounds.
 */
#include <inline_c.h>

#include "psxpc.h"

/* The GTE was moved to a place x, y, z from the middle of the view, turned by the
 * rotation it has and cut to whole units: gives it the rest back, or what stands still
 * would shake by up to a unit while the camera moves. */
void nd_exact_place(int x, int y, int z)
{
    unsigned long r[5];
    int i, rest[3];

    if (!psx_exact_enabled())
    {
        return;
    }
    for (i = 0; i < 5; i++)
    {
        r[i] = psx_gte_cfc2(i);
    }
#define LOW(n)  ((int)(short)(r[n] & 0xFFFF))
#define HIGH(n) ((int)(short)(r[n] >> 16))
    /* only the lowest 12 bits matter: the product may wrap */
    rest[0] = (int)(((unsigned)LOW(0) * x + (unsigned)HIGH(0) * y + (unsigned)LOW(1) * z) & 0xFFF);
    rest[1] = (int)(((unsigned)HIGH(1) * x + (unsigned)LOW(2) * y + (unsigned)HIGH(2) * z) & 0xFFF);
    rest[2] = (int)(((unsigned)LOW(3) * x + (unsigned)HIGH(3) * y + (unsigned)LOW(4) * z) & 0xFFF);
#undef LOW
#undef HIGH
    psx_exact_addtr((float)rest[0], (float)rest[1], (float)rest[2]);
}
