/*
 * stable.c: Stable 3D. psx.dll keeps the exact place of each corner that the GTE
 * projects (exact.c), and the game's code takes it along where it copies one
 * (KEEP_XY in nd_pc.h). What is here is for what the game itself rounds.
 */
#include <inline_c.h>
#include <math.h>
#include <string.h>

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

/* ---- the camera's angles ---- */

double nd_turn_rest[3];
const short *nd_view_angles;

#define UNIT (3.14159265358979323846 / 2048)

typedef double Turn[3][3];

static void mult(Turn out, Turn a, Turn b)
{
    Turn r;
    int i, j;

    for (i = 0; i < 3; i++)
    {
        for (j = 0; j < 3; j++)
        {
            r[i][j] = a[i][0] * b[0][j] + a[i][1] * b[1][j] + a[i][2] * b[2][j];
        }
    }
    memcpy(out, r, sizeof(r));
}

/* m turned around an axis, as the game does it */
static void turn(Turn m, int axis, double angle)
{
    Turn r = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    int a = (axis + 1) % 3, b = (axis + 2) % 3;

    r[a][a] = r[b][b] = cos(angle * UNIT);
    r[b][a] = sin(angle * UNIT);
    r[a][b] = -r[b][a];
    mult(m, m, r);
}

/* From what is seen with m to what is with whole, which has the camera's axes in its columns: it is put there. */
static int turn_from(const MATRIX *m, Turn whole)
{
    Turn w, a, inv;
    double det;
    int i, j;

    for (i = 0; i < 3; i++)
    {
        for (j = 0; j < 3; j++)
        {
            w[i][j] = whole[j][i];
            a[i][j] = m->m[i][j] / 4096.0;
            if (fabs(w[i][j] - a[i][j]) > 0.03)
            {
                return 0; /* the matrix is of something else */
            }
        }
    }
    for (i = 0; i < 3; i++)
    {
        for (j = 0; j < 3; j++)
        {
            int c = (j + 1) % 3, d = (j + 2) % 3, e = (i + 1) % 3, f = (i + 2) % 3;

            inv[i][j] = a[c][e] * a[d][f] - a[c][f] * a[d][e];
        }
    }
    det = a[0][0] * inv[0][0] + a[0][1] * inv[1][0] + a[0][2] * inv[2][0];
    for (i = 0; i < 9; i++)
    {
        inv[0][i] /= det;
    }
    mult(whole, w, inv);
    return 1;
}

static void turn_to(Turn m, const short *angles, const double *rest)
{
    turn(m, 1, angles[1] + rest[1]);
    turn(m, 0, angles[0] + rest[0]);
    turn(m, 2, angles[2] + rest[2]);
}

/* of the view that was set last, which a panorama gives back */
static Turn view;
static int view_on;

void nd_turn_view(const MATRIX *m)
{
    Turn w = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};

    view_on = 0;
    if (nd_view_angles != NULL && psx_exact_enabled())
    {
        turn_to(w, nd_view_angles, nd_turn_rest);
        view_on = turn_from(m, w);
        memcpy(view, w, sizeof(view));
    }
    nd_view_angles = NULL;
    psx_exact_turn(view_on ? &view[0][0] : NULL);
}

void nd_turn_panorama(const MATRIX *m, const short *angles, const short *back)
{
    static const double none[3];
    Turn w = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};

    if (psx_exact_enabled())
    {
        turn(w, 2, -back[2]);
        turn(w, 0, -back[0]);
        turn(w, 1, 0x800 - back[1]);
        turn_to(w, angles, nd_view_angles == angles ? nd_turn_rest : none);
        psx_exact_turn(turn_from(m, w) ? &w[0][0] : NULL);
    }
    nd_view_angles = NULL;
}

void nd_turn_panorama_end(void)
{
    psx_exact_turn(view_on ? &view[0][0] : NULL);
}

long nd_ratan2(long y, long x, double *rest)
{
    long n = ratan2(y, x);

    *rest = x == 0 && y == 0 ? 0 : atan2((double)y, (double)x) / UNIT - n;
    if (fabs(*rest) > 2)
    {
        *rest = 0; /* from one side of half a turn to the other */
    }
    return n;
}
