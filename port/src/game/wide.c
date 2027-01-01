/*
 * wide.c: Hor+. While a stage is played the two pictures are wider than the PS1's
 * 320 pixels, and are (with 60 FPS too, when they are three) in VRAM of their own below the PS1's (psx_wide_buffer).
 *
 * The game puts everything around the middle of the picture, so only what
 * covers all of it (WIDE_X and so on in nd_pc.h) and what decides what is in
 * view need to know. The screens that take the place of the game, such as
 * the menu, the movies and the locks of the doors, stay 320 wide: they are
 * made of pictures of that size.
 */
#include <libetc.h>
#include <libgpu.h>
#include <libgte.h>

#include "psxpc.h"

extern void nd_screen_changed(void); /* decomp: draw_screen.cpp */

int nd_side;      /* pixels more at each side in a stage, 0: no Hor+ */
int nd_wide;      /* the wide pictures are the ones in use */
int nd_turning;
int nd_logo;
int nd_movie;
int nd_seen_more; /* pixels around the picture that are drawn too, with 60 FPS */
int nd_wide_next; /* the next Screen is over the game: as wide as it */

void nd_wide_start(void)
{
    nd_side = (psx_wide_width() - 320) / 2;
    nd_wide = nd_wide_next = nd_movie = 0;
    nd_seen_more = psx_tween_on() ? 64 : 0;
}

/* 1: the wide pictures from now on, 0: the PS1's */
void nd_wide_set(int on)
{
    /* the first picture to be shown has what was there the last time */
    RECT area;
    int i, x, y;

    if ((nd_side == 0 && !psx_tween_on()) || nd_wide == on)
    {
        return;
    }
    nd_wide = on;
    DrawSync(0);
    if (on)
    {
        for (i = 0; i < 2; i++)
        {
            psx_wide_buffer(i, &x, &y);
            setRECT(&area, x, y, 320 + 2 * nd_side, 240);
            ClearImage(&area, 0, 0, 0);
        }
    }
    else
    {
        setRECT(&area, 0, 0, 320, 480);
        ClearImage(&area, 0, 0, 0);
    }
    nd_screen_changed();
}

/* The place in VRAM of what is at x, y on the PS1, in the first picture (n: 0) or in the second, 240 lines below */
void nd_wide_place(int n, short *x, short *y)
{
    int bx, by;

    if (nd_wide)
    {
        psx_wide_buffer(n, &bx, &by);
        *x += bx + nd_side;
        *y += by - n * 240;
    }
}

/* The same for an area; one that is all of the PS1's width is all of the wide one's */
void nd_wide_area(int n, RECT *area)
{
    if (nd_wide)
    {
        int all = area->x == 0 && area->w == 320;

        nd_wide_place(n, &area->x, &area->y);
        if (all)
        {
            area->x -= nd_side;
            area->w += 2 * nd_side;
        }
    }
}

/*
 * A room is a picture around the camera that seldom goes all the way round: from
 * min to max, 4096 the turn. The game keeps the middle of the view 0x240 from its
 * ends, for a view that is half 0x200 at each side; this one takes in more.
 */
int nd_wide_edge(int min, int max)
{
    int edge = 0x240;

    if (nd_side != 0 && max - min < 0x1000)
    {
        edge += ratan2(160 + nd_side, 160) - 0x200;
        if (edge > (max - min) / 2)
        {
            edge = (max - min) / 2;
        }
        if (edge < 0x240)
        {
            edge = 0x240;
        }
    }
    return edge;
}
