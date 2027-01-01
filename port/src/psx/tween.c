/*
 * tween.c: 60 pictures a second (fps_limit=60).
 *
 * The game goes on in steps, 30 a second, and draws the picture of each. With
 * this there is one more between every two, half a step back from the newest:
 * its primitives are the newest picture's, each corner where it was half a step
 * earlier. The game itself is the same, and so is when it reads the pad, and a
 * step's picture is shown when it always was (libgpu.c, psx_pictures).
 *
 * What the GTE projects while the game draws is kept: the place from the
 * camera, and the matrix. A model's corners move with its matrix, which is
 * looked up in the step before by who drew it (the task) and the model's own
 * data; what changes its shape, and anything else that is projected, point by
 * point. What has no match moves as if it stood still in the level, with the
 * camera. A primitive's corners are found by their packed x, y; those around a
 * projected place, as in a flare, move with it. What was not projected is the
 * HUD, which stays.
 *
 * A step can have more than one camera, of screens over the game, and what is
 * drawn before the camera moves is seen from where it was: each place knows its own.
 */
#include <float.h>
#include <math.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "libgte.h"
#include "libgpu.h"
#include "libetc.h"
#include "psx_internal.h"
#include "psxpc.h"

#define MAX_POINTS   0x10000
#define MAX_PLACES   0x4000
#define MAX_TASKS    0x800
#define MAX_LINKS    0x8000
#define TASK_HASH    1024
#define WORD_HASH    8192
#define GROUP        8     /* how many of the last points something can be around */
#define MAX_CAMS     8
#define TURN_LIMIT   0.9   /* the cosine of the most the camera turns in a step: more is a cut */
#define FARTHEST     4000
#define MOVE_LIMIT   1200. /* and the farthest that it goes */
#define FAR_AWAY     1e6

/* a projected point */
typedef struct Point
{
    float at[3]; /* from the camera, in the level's units */
    float x, y;  /* on the screen, not rounded (only with stable geometry) */
    uint32_t word;
    int place;
    int before; /* the one before with the same hash of its word, or -1 */
} Point;

/* a matrix that points were projected with */
typedef struct Place
{
    double m[3][3], t[3];
    int16_t rt[3][3];
    int32_t tr[3];
    int h;
    int cam;
    int sky; /* so far away that only the turns of the camera move it */
    double x, y;
    const void *model; /* the first corner of the model, or NULL: points of no model */
    int nth;           /* of those with that model, or of no model, in the task */
    int first, count;  /* its points */
    int task;
    int state;       /* 0: not looked up yet */
    int match;       /* the points in the step before, or -1 */
    double a[3][3], b[3]; /* from the picture's place to that of the half step */
} Place;

typedef struct Task
{
    const void *task;
    int again; /* how many times it drew before in the step */
    int first, count; /* its places */
    int points;       /* its first point */
    int next;
    int loose; /* places of no model */
} Task;

/* a primitive that was put in the ordering table */
typedef struct Link
{
    const void *prim;
    int task;
    int group, end; /* the points made just before it, since the last one */
    int next;
} Link;

typedef struct Cam
{
    double r[3][3], inv[3][3], c[3]; /* r * (place - c) */
    double half_r[3][3], half_c[3];  /* half a step before */
    int ok, state, cut;
} Cam;

typedef struct Step
{
    Cam cam[MAX_CAMS]; /* the first is the last of the step before */
    int cams;
    int points, places, tasks;
    Point *point;
    Place *place;
    Task task[MAX_TASKS];
    int hash[TASK_HASH];
} Step;

static Step steps[2], *now = &steps[0], *was = &steps[1];
static Link *links;
static int num_links, link_hash[WORD_HASH], word_hash[WORD_HASH];
static int have_was; /* the step before is there, and it is the one before */
static int full;
static int shown; /* the links are those of the step whose pictures are drawn next */
int psx_tween_rec;
static struct
{
    const char *lo, *hi, *scratch;
} memory;

/* ---- matrices ---- */

static void mul(double out[3][3], double a[3][3], double b[3][3])
{
    int i, j;

    for (i = 0; i < 3; i++)
    {
        for (j = 0; j < 3; j++)
        {
            out[i][j] = a[i][0] * b[0][j] + a[i][1] * b[1][j] + a[i][2] * b[2][j];
        }
    }
}

static void turn(double out[3], double m[3][3], const double v[3])
{
    double r[3];
    int i;

    for (i = 0; i < 3; i++)
    {
        r[i] = m[i][0] * v[0] + m[i][1] * v[1] + m[i][2] * v[2];
    }
    memcpy(out, r, sizeof(r));
}

static int invert(double out[3][3], double m[3][3])
{
    double det, size = 0;
    int i, j;

    for (i = 0; i < 3; i++)
    {
        for (j = 0; j < 3; j++)
        {
            int a = (j + 1) % 3, b = (j + 2) % 3, c = (i + 1) % 3, d = (i + 2) % 3;

            out[i][j] = m[a][c] * m[b][d] - m[a][d] * m[b][c];
            size += m[i][j] * m[i][j];
        }
    }
    det = m[0][0] * out[0][0] + m[0][1] * out[1][0] + m[0][2] * out[2][0];
    if (fabs(det) <= 1e-4 * size * sqrt(size) || size < 1e-9)
    {
        return 0;
    }
    for (i = 0; i < 3; i++)
    {
        for (j = 0; j < 3; j++)
        {
            out[i][j] /= det;
        }
    }
    return 1;
}

/* the matrix in the middle of two: its columns turn, and grow, half of the way. 0 if they are too far apart. */
static int middle(double out[3][3], double a[3][3], double b[3][3])
{
    int i, j;

    for (j = 0; j < 3; j++)
    {
        double la = 0, lb = 0, l = 0, dot = 0, k;

        for (i = 0; i < 3; i++)
        {
            la += a[i][j] * a[i][j];
            lb += b[i][j] * b[i][j];
            dot += a[i][j] * b[i][j];
            out[i][j] = a[i][j] + b[i][j];
            l += out[i][j] * out[i][j];
        }
        if (dot <= 0 && la > 0 && lb > 0)
        {
            return 0;
        }
        k = l > 0 ? (sqrt(la) + sqrt(lb)) / 2 / sqrt(l) : 0;
        for (i = 0; i < 3; i++)
        {
            out[i][j] *= k;
        }
    }
    return 1;
}

/* ---- while the game draws ---- */

static unsigned hash_of(const void *p, int size)
{
    return ((uint32_t)(size_t)p >> 2) * 2654435761u >> 16 & (size - 1);
}

static unsigned word_of(uint32_t w)
{
    return (w * 2654435761u) >> 19;
}

void psx_tween_memory(const void *image, unsigned int size, const void *scratch)
{
    memory.lo = image;
    memory.hi = memory.lo + size;
    memory.scratch = scratch;
}

int psx_tween_on(void)
{
    return psx_fps60;
}

/* The game starts to draw a step. */
void psx_tween_begin(void)
{
    Step *s = was;
    int i;

    if (!psx_fps60)
    {
        return;
    }
    if (links == NULL)
    {
        links = malloc(MAX_LINKS * sizeof(*links));
        for (i = 0; i < 2; i++)
        {
            steps[i].point = malloc(MAX_POINTS * sizeof(Point));
            steps[i].place = malloc(MAX_PLACES * sizeof(Place));
        }
    }
    was = now;
    now = s;
    now->points = now->places = now->tasks = 0;
    now->cam[0] = was->cam[was->cams > 0 ? was->cams - 1 : 0];
    now->cam[0].state = 0;
    now->cams = 1;
    if (!have_was)
    {
        was->cams = 0;
    }
    num_links = 0;
    shown = 0;
    full = 0;
    memset(now->hash, -1, sizeof(now->hash));
    memset(link_hash, -1, sizeof(link_hash));
    memset(word_hash, -1, sizeof(word_hash));
    have_was = 1;
    psx_tween_rec = 1;
    psx_tween_task(NULL);
}

/* The camera is another from here on: its rotation, and where it is. */
void psx_tween_view(const void *matrix, const long *place)
{
    const MATRIX *v = matrix;
    Cam *c;
    int i, j;

    if (!psx_tween_rec)
    {
        return;
    }
    if (now->cams == MAX_CAMS)
    {
        now->cams--;
    }
    c = &now->cam[now->cams++];
    for (i = 0; i < 3; i++)
    {
        for (j = 0; j < 3; j++)
        {
            c->r[i][j] = v->m[i][j] / 4096.0;
        }
        c->c[i] = place[i];
    }
    psx_gte_whole(c->r, NULL);
    c->ok = invert(c->inv, c->r);
    c->state = 0;
}

void psx_tween_task(const void *task)
{
    Task *t;
    unsigned h = hash_of(task, TASK_HASH);
    int i, again = 0;

    if (!psx_tween_rec)
    {
        return;
    }
    if (now->tasks == MAX_TASKS)
    {
        full = 1;
        return;
    }
    /* one that has not drawn yet since the last call has nothing to be told apart by */
    for (i = now->hash[h]; i >= 0; i = now->task[i].next)
    {
        if (now->task[i].task == task)
        {
            again = now->task[i].again + 1;
            break;
        }
    }
    t = &now->task[now->tasks];
    t->task = task;
    t->again = again;
    t->first = now->places;
    t->count = 0;
    t->loose = 0;
    t->points = now->points;
    t->next = now->hash[h];
    now->hash[h] = now->tasks++;
}

void psx_tween_end(void)
{
    if (psx_tween_rec && full)
    {
        static int said;

        if (!said)
        {
            psx_log("60 fps: more than there is room for (%d points, %d places, %d tasks, %d primitives)\n", now->points,
                    now->places, now->tasks, num_links);
        }
        said = 1;
    }
    shown = psx_tween_rec;
    psx_tween_rec = 0;
}

/* what is in the level is not what was there before: no picture between the two */
void psx_tween_stop(void)
{
    have_was = 0;
    shown = 0;
    psx_tween_rec = 0;
}

static void forget(Step *s, const void *task)
{
    int i;

    for (i = s->tasks > 0 ? s->hash[hash_of(task, TASK_HASH)] : -1; i >= 0; i = s->task[i].next)
    {
        if (s->task[i].task == task)
        {
            s->task[i].task = NULL;
        }
    }
}

/* a task was made, where there may have been another in the last step */
void psx_tween_new(const void *task)
{
    if (psx_fps60)
    {
        forget(now, task);
        forget(was, task);
    }
}

/* The GTE projected a point. rt, tr: its matrix; v: where the point was read from; e: its exact place. */
void psx_tween_point(const double at[3], uint32_t word, const int16_t rt[3][3], const int32_t tr[3], int h, double x,
    double y, const void *v, const PsxExact *e)
{
    Place *p = now->places > 0 ? &now->place[now->places - 1] : NULL;
    const char *from = v;
    Task *t = &now->task[now->tasks - 1];
    Point *q;
    unsigned k;
    int i, j;

    /* a model: not what the game puts together where it keeps its work */
    if (from < memory.lo || from >= memory.hi || (from >= memory.scratch && from < memory.scratch + 0x400))
    {
        v = NULL;
    }
    if (now->points == MAX_POINTS)
    {
        full = 1;
        return;
    }
    if (p == NULL || p->task != now->tasks - 1 || (p->model == NULL && v != NULL) || p->sky ||
        p->cam != now->cams - 1 || p->h != h || memcmp(p->rt, rt, sizeof(p->rt)) != 0 || memcmp(p->tr, tr, sizeof(p->tr)) != 0)
    {
        if (now->places == MAX_PLACES)
        {
            full = 1;
            return;
        }
        p = &now->place[now->places++];
        memcpy(p->rt, rt, sizeof(p->rt));
        memcpy(p->tr, tr, sizeof(p->tr));
        for (i = 0; i < 3; i++)
        {
            for (j = 0; j < 3; j++)
            {
                p->m[i][j] = rt[i][j] / 4096.0;
            }
            p->t[i] = tr[i];
        }
        psx_gte_whole(p->m, p->t);
        p->cam = now->cams - 1;
        p->sky = 0;
        p->h = h;
        p->x = x;
        p->y = y;
        p->model = v;
        p->nth = 0;
        p->first = now->points;
        p->count = 0;
        p->task = now->tasks - 1;
        p->state = 0;
        t->count++;
        if (v == NULL)
        {
            p->nth = t->loose++;
        }
        else
        {
            for (i = t->first; i < now->places - 1; i++)
            {
                p->nth += now->place[i].model == v;
            }
        }
    }
    q = &now->point[now->points];
    for (i = 0; i < 3; i++)
    {
        q->at[i] = (float)at[i];
    }
    q->x = e->x;
    q->y = e->y;
    q->word = word;
    q->place = now->places - 1;
    k = word_of(word);
    q->before = word_hash[k];
    word_hash[k] = now->points++;
    p->count++;
}

/* The game put something at x, y on the screen by itself, and it is as far as the sky. */
void psx_tween_far(unsigned int word, int h)
{
    static const int16_t none[3][3];
    static const int32_t at0[3];
    double at[3];
    PsxExact e;
    Place *p;

    if (!psx_tween_rec || now->places == MAX_PLACES)
    {
        return;
    }
    at[0] = (int16_t)word * FAR_AWAY / h;
    at[1] = (int16_t)(word >> 16) * FAR_AWAY / h;
    at[2] = FAR_AWAY;
    e.x = (int16_t)word;
    e.y = (int16_t)(word >> 16);
    p = now->places > 0 ? &now->place[now->places - 1] : NULL;
    if (p != NULL && p->sky && p->task == now->tasks - 1 && p->cam == now->cams - 1)
    {
        /* one more of the same: the matrix is no matter */
        p->sky = 0;
        psx_tween_point(at, word, p->rt, p->tr, p->h, 0, 0, NULL, &e);
    }
    else
    {
        int sky = p != NULL && p->sky;

        if (p != NULL)
        {
            p->sky = 1; /* no other's */
        }
        psx_tween_point(at, word, none, at0, h, 0, 0, NULL, &e);
        if (p != NULL)
        {
            p->sky = sky;
        }
        p = &now->place[now->places - 1];
    }
    p->sky = 1;
}

/* PRIM_ADDR: a primitive goes into the ordering table */
unsigned int psx_tween_link(const void *prim)
{
    if (psx_tween_rec)
    {
        const Link *last = num_links > 0 ? &links[num_links - 1] : NULL;
        Link *l = &links[num_links];
        unsigned h = hash_of(prim, WORD_HASH);

        if (num_links == MAX_LINKS)
        {
            full = 1;
            return psx_link(prim);
        }
        l->prim = prim;
        l->task = now->tasks - 1;
        l->end = now->points;
        l->group = last != NULL && last->task == l->task ? last->end : now->task[l->task].points;
        if (l->group == l->end && last != NULL && last->task == l->task)
        {
            l->group = last->group; /* more around the same place */
        }
        l->next = link_hash[h];
        link_hash[h] = num_links++;
    }
    return psx_link(prim);
}

/* the primitives from `from` to `to` are the HUD's */
void psx_tween_fixed(const void *from, const void *to)
{
    int i;

    for (i = num_links - 1; psx_tween_rec && i >= 0 && links[i].task == now->tasks - 1; i--)
    {
        if ((const char *)links[i].prim >= (const char *)from && (const char *)links[i].prim < (const char *)to)
        {
            links[i].task = -1;
        }
    }
}

/* ---- the picture in between ---- */

/* where a camera was half a step before; cut set: it was somewhere else */
static Cam *half_cam(int i)
{
    Cam *c = &now->cam[i];
    const Cam *b = was->cams == 0 ? NULL : &was->cam[i < was->cams ? i : was->cams - 1];
    double dot = 0, far_ = 0;
    int j, k;

    if (c->state)
    {
        return c;
    }
    c->state = 1;
    c->cut = 1;
    if (b == NULL || !b->ok || !c->ok)
    {
        return c;
    }
    for (j = 0; j < 3; j++)
    {
        for (k = 0; k < 3; k++)
        {
            dot += c->r[j][k] * b->r[j][k];
        }
        c->half_c[j] = (c->c[j] + b->c[j]) / 2;
        far_ += (c->c[j] - b->c[j]) * (c->c[j] - b->c[j]);
    }
    c->cut = (dot - 1) / 2 < TURN_LIMIT || far_ > MOVE_LIMIT * MOVE_LIMIT || !middle(c->half_r, (double(*)[3])b->r, c->r);
    if (psx_trace_on && c->cut)
    {
        psx_log("60 fps: a cut, %.0f away, turned %.3f\n", sqrt(far_), (dot - 1) / 2);
    }
    return c;
}

static const Task *task_before(const Task *t)
{
    int i;

    for (i = was->hash[hash_of(t->task, TASK_HASH)]; i >= 0; i = was->task[i].next)
    {
        if (was->task[i].task == t->task && was->task[i].again == t->again)
        {
            return &was->task[i];
        }
    }
    return NULL;
}

static double distance(const double a[3], const double b[3])
{
    return sqrt((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2]));
}

/* where a place is in the level */
static void in_level(double out[3], Step *s, const Place *p)
{
    int i;

    turn(out, s->cam[p->cam].inv, p->t);
    for (i = 0; i < 3; i++)
    {
        out[i] += s->cam[p->cam].c[i];
    }
}

/* where point i is in the level */
static void point_in_level(double out[3], Step *s, int i)
{
    Cam *c = &s->cam[s->place[s->point[i].place].cam];
    double at[3];
    int k;

    for (k = 0; k < 3; k++)
    {
        at[k] = s->point[i].at[k];
    }
    turn(out, c->inv, at);
    for (k = 0; k < 3; k++)
    {
        out[k] += c->c[k];
    }
}

/* Whether the points of p are where points of q were, even if not in the same order: the ground, whose
 * tiles are those around the camera, or a trail that gets a new end. Some of them are tried. Not when they all
 * are close to the same ones of q: the side of a door at its hinge stays too, and the rest of it folds. */
static int stands_still(const Place *p, const Place *q)
{
    int tries = p->count < 9 ? p->count : 9, same = 0, i, j;
    double farthest = 0;

    for (i = 0; i < tries; i++)
    {
        int n = p->first + (tries > 1 ? (int)((double)i * (p->count - 1) / (tries - 1)) : 0);
        const float *at = now->point[n].at;
        double w[3], w0[3], near_ = (4 + (fabs(at[0]) + fabs(at[1]) + fabs(at[2])) / 2048);

        point_in_level(w, now, n);
        point_in_level(w0, was, q->first + n - p->first);
        farthest = fmax(farthest, distance(w, w0));
        for (j = q->first; j < q->first + q->count; j++)
        {
            point_in_level(w0, was, j);
            if (distance(w, w0) < near_)
            {
                same++;
                break;
            }
        }
    }
    return same * 2 > tries && farthest > 200;
}

/* Are the points of p where those of q were in the model's own space? */
static int same_shape(const Place *p, const Place *q, double inv[3][3])
{
    double inv0[3][3], v[3], l[3], l0[3];
    int i, j;

    if (!invert(inv0, (double(*)[3])q->m))
    {
        return 0;
    }
    for (i = 0; i < 4; i++)
    {
        int n = i * (p->count - 1) / 3;

        for (j = 0; j < 3; j++)
        {
            v[j] = now->point[p->first + n].at[j] - p->t[j];
        }
        turn(l, inv, v);
        for (j = 0; j < 3; j++)
        {
            v[j] = was->point[q->first + n].at[j] - q->t[j];
        }
        turn(l0, inv0, v);
        if (distance(l, l0) > 1.5 + (fabs(l[0]) + fabs(l[1]) + fabs(l[2])) / 2048)
        {
            return 0;
        }
    }
    return 1;
}

/* how a place's points move */
/* Something that was not there the step before, is around the camera and would be much nearer half a step back
 * if it stood still in the level: it goes with the camera, as what is on the same train does. */
static void just_come(Place *p)
{
    double old[3];
    int i, j;

    turn(old, p->a, p->t);
    old[2] += p->b[2];
    if (p->model == NULL || p->sky || (p->t[2] > 0 && old[2] * 2 > p->h && old[2] * 1.25 > p->t[2]))
    {
        return;
    }
    for (i = 0; i < 3; i++)
    {
        for (j = 0; j < 3; j++)
        {
            p->a[i][j] = i == j;
        }
        p->b[i] = 0;
    }
}

static void look_up(Place *p)
{
    const Task *t = &now->task[p->task], *b = t->task != NULL ? task_before(t) : NULL;
    const Place *q = NULL, *nearest = NULL;
    double inv[3][3], w[3][3], w0[3][3], wh[3][3], wt[3], w0t[3], d, least = 1e12;
    Cam *c = half_cam(p->cam);
    int i, j, n = 0, n0 = 0;

    p->state = 1;
    p->match = -1;
    if (c->cut)
    {
        /* the picture in between is that of the new place too */
        for (i = 0; i < 3; i++)
        {
            for (j = 0; j < 3; j++)
            {
                p->a[i][j] = i == j;
            }
            p->b[i] = 0;
        }
        return;
    }
    /* with nothing better: it stands still in the level */
    mul(p->a, c->half_r, c->inv);
    for (i = 0; i < 3; i++)
    {
        wt[i] = p->sky ? 0 : c->c[i] - c->half_c[i];
    }
    turn(p->b, c->half_r, wt);
    if (b == NULL || p->sky)
    {
        just_come(p);
        return;
    }
    if (p->model == NULL)
    {
        n = t->loose;
        n0 = b->loose;
    }
    else
    {
        for (i = 0; i < t->count; i++)
        {
            n += now->place[t->first + i].model == p->model;
        }
        in_level(wt, now, p);
    }
    for (i = 0; i < b->count; i++)
    {
        const Place *r = &was->place[b->first + i];

        if (r->model == p->model)
        {
            n0 += p->model != NULL;
            if (r->nth == p->nth)
            {
                q = r;
            }
            if (p->model != NULL)
            {
                in_level(w0t, was, r);
                d = distance(wt, w0t);
                if (d < least)
                {
                    least = d;
                    nearest = r;
                }
            }
        }
    }
    if (p->model == NULL)
    {
        if (q != NULL && n == n0 && p->count == q->count && !stands_still(p, q))
        {
            p->match = q->first;
        }
        return;
    }
    /* with more or fewer of them than before, or with one that did not move, the order does not count */
    if (q == NULL || n != n0 || (least < 16 && distance(p->t, q->t) >= 16)) /* what goes with the camera did not move for it */
    {
        q = nearest;
    }
    if (q == NULL && t->count == 1 && b->count == 1 && invert(inv, p->m))
    {
        /* another model in the place of the one before, as a head that blinks: if it has the same shape, it moves on */
        const Place *r = &was->place[b->first];

        if (r->model != NULL && r->count == p->count && same_shape(p, r, inv))
        {
            q = r;
        }
    }
    if (q == NULL)
    {
        just_come(p);
        return;
    }
    if (!invert(inv, p->m) || (p->count == q->count && !same_shape(p, q, inv)))
    {
        if (p->count == q->count && !stands_still(p, q))
        {
            p->match = q->first;
        }
        return;
    }
    mul(w, c->inv, p->m);
    memcpy(w0, q->m, sizeof(w0));
    mul(wh, was->cam[q->cam].inv, w0);
    memcpy(w0, wh, sizeof(w0));
    in_level(w0t, was, q);
    if (distance(wt, w0t) > (n != n0 ? 400 : fabs(p->t[2]) * 0.25 + 1024) || !middle(wh, w0, w))
    {
        return;
    }
    mul(w, c->half_r, wh);
    mul(p->a, w, inv);
    for (i = 0; i < 3; i++)
    {
        wt[i] = (wt[i] + w0t[i]) / 2 - c->half_c[i];
    }
    turn(wt, c->half_r, wt);
    turn(w0t, p->a, p->t);
    for (i = 0; i < 3; i++)
    {
        p->b[i] = wt[i] - w0t[i];
    }
}

/* where a point is on the screen, as the GTE has it */
static double project(const double at[3], const Place *p, double *x, double *y)
{
    double k = at[2] * 2 <= p->h ? 2 : p->h / at[2];

    *x = p->x + at[0] * k;
    *y = p->y + at[1] * k;
    return k;
}

/* where `at` was half a step ago, from the camera there. It moves as point i, or is it. */
static void half_place(int i, const double at[3], double old[3])
{
    Place *p = &now->place[now->point[i].place];
    int j;

    if (!p->state)
    {
        look_up(p);
    }
    turn(old, p->a, at);
    for (j = 0; j < 3; j++)
    {
        old[j] += p->b[j];
    }
    if (p->match >= 0)
    {
        const Cam *c = &now->cam[p->cam];
        double w[3], w0[3], v[3];

        point_in_level(w, now, i);
        point_in_level(w0, was, p->match + i - p->first);
        for (j = 0; j < 3; j++)
        {
            v[j] = (w[j] + w0[j]) / 2 - c->half_c[j];
        }
        if (distance(w, w0) <= fabs(at[2]) * 0.5 + 512)
        {
            turn(old, (double(*)[3])c->half_r, v);
        }
    }
}

/* where point i was half a step ago: x, y, and what it moved. Returns how much larger it was, or 0 if it
 * is too near, or behind the camera, in one of the two: then the GTE has it anywhere. */
static double back(int i, double *x, double *y, double *dx, double *dy)
{
    const Point *q = &now->point[i];
    const Place *p = &now->place[q->place];
    double at[3], old[3], x0, y0, k, k0;
    int j;

    for (j = 0; j < 3; j++)
    {
        at[j] = q->at[j];
    }
    k0 = project(at, p, &x0, &y0);
    half_place(i, at, old);
    k = project(old, p, x, y);
    *dx = *x - x0;
    *dy = *y - y0;
    return k == 2 || k0 == 2 ? 0 : k / k0;
}

/* a coordinate that the GTE cut to its range is cut in the picture in between too: the shape is the same */
static double cut_as(double v, int now_at)
{
    return now_at <= -1024 && v < -1024 ? -1024 : now_at >= 1023 && v > 1023 ? 1023 : v;
}

static uint32_t packed(double x, double y)
{
    int ix = (int)floor(fmax(-1e6, fmin(1e6, x))), iy = (int)floor(fmax(-1e6, fmin(1e6, y)));

    /* farther than the GPU takes, so that the edges of what is near keep their direction */
    ix = ix < -FARTHEST ? -FARTHEST : ix > FARTHEST ? FARTHEST : ix;
    iy = iy < -FARTHEST ? -FARTHEST : iy > FARTHEST ? FARTHEST : iy;
    return (uint32_t)(ix & 0xFFFF) | (uint32_t)iy << 16;
}

/* The point that a corner is, or -1. Of several in the same pixel it is the nearest one to `near_`,
 * another corner's, or the newest without it. more: set if there were several. */
static int find_word(const Link *l, uint32_t word, int near_, int *more)
{
    int i, best = -1, first = now->task[l->task].points;
    double least = 1e30;

    for (i = word_hash[word_of(word)]; i >= first; i = now->point[i].before)
    {
        const Point *p = &now->point[i], *q = &now->point[near_ < 0 ? i : near_];
        double x = p->at[0] - q->at[0], y = p->at[1] - q->at[1], z = p->at[2] - q->at[2], d = x * x + y * y + z * z;

        if (i >= l->end || p->word != word)
        {
            continue;
        }
        if (best >= 0 && more != NULL && memcmp(p->at, now->point[best].at, sizeof(p->at)) != 0)
        {
            *more = 1;
        }
        if (d < least)
        {
            least = d;
            best = i;
        }
    }
    return best;
}

/* the same for a corner that the game moved by a pixel, so that there are no holes beside it */
static int find_around(const Link *l, uint32_t word, int near_)
{
    int k;

    for (k = 0; k < 9; k++)
    {
        int x = (int16_t)word + k % 3 - 1, y = (int16_t)(word >> 16) + k / 3 - 1;
        int i = k == 4 ? -1 : find_word(l, (uint32_t)(x & 0xFFFF) | (uint32_t)y << 16, near_, NULL);

        if (i >= 0)
        {
            return i;
        }
    }
    return -1;
}

/* Of several points in the pixel of the corner at w, in the game's packet, the one it was made from: its exact place
 * says which. -1: it has none. Those of something thin are all in the same pixels. */
static int find_exact(const Link *l, const uint32_t *w)
{
    int i, first = now->task[l->task].points;
    PsxExact e;

    if (!psx_exact_load(w, *w, &e))
    {
        return -1;
    }
    for (i = word_hash[word_of(*w)]; i >= first; i = now->point[i].before)
    {
        const Point *p = &now->point[i];

        if (i < l->end && p->word == *w && p->x == e.x && p->y == e.y)
        {
            return i;
        }
    }
    return -1;
}

/* The points that the n corners at w are, or -1. Returns how many are none. w: in the game's packet */
static int find_corners(const Link *l, const uint32_t *const w[], int n, int found[])
{
    int k, several[64], sure = -1, missing = 0;

    for (k = 0; k < n; k++)
    {
        several[k] = 0;
        found[k] = find_word(l, *w[k], -1, &several[k]);
        if (several[k])
        {
            int i = find_exact(l, w[k]);

            if (i >= 0)
            {
                found[k] = i;
                several[k] = 0;
            }
        }
        if (found[k] >= 0 && !several[k])
        {
            sure = found[k];
        }
    }
    for (k = 0; k < n; k++)
    {
        if (found[k] >= 0 && several[k] && sure >= 0)
        {
            found[k] = find_word(l, *w[k], sure, NULL);
        }
        else if (found[k] < 0 && n >= 3)
        {
            found[k] = find_around(l, *w[k], sure);
        }
        missing += found[k] < 0;
    }
    return missing;
}

/* Of the last points before the primitive, the one that the corner at x, y is around, or -1. box: the primitive's. */
static int nearest_point(const Link *l, int x, int y, const int box[4])
{
    int i, best = -1;
    double least = 1e12;

    for (i = l->group < l->end - GROUP ? l->end - GROUP : l->group; i < l->end; i++)
    {
        int px = (int16_t)now->point[i].word, py = (int16_t)(now->point[i].word >> 16);
        double d = (double)(px - x) * (px - x) + (double)(py - y) * (py - y);

        if (d < least && (d <= 24 * 24 || (px >= box[0] - 8 && px <= box[2] + 8 && py >= box[1] - 8 && py <= box[3] + 8)))
        {
            least = d;
            best = i;
        }
    }
    return best;
}

static void box_of(const uint32_t *const w[], int n, int box[4])
{
    int k;

    box[0] = box[1] = 0x7FFF;
    box[2] = box[3] = -0x8000;
    for (k = 0; k < n; k++)
    {
        int x = (int16_t)*w[k], y = (int16_t)(*w[k] >> 16);

        box[0] = x < box[0] ? x : box[0];
        box[1] = y < box[1] ? y : box[1];
        box[2] = x > box[2] ? x : box[2];
        box[3] = y > box[3] ? y : box[3];
    }
}

/* moves the n corners at w, a copy of the packet; made: where the packet itself is, from there */
static void move_corners(const Link *l, uint32_t *w[], int n, ptrdiff_t made)
{
    int k, found[64], some = 0, missing, box[4];
    const uint32_t *own[64];
    double sx = 0, sy = 0;

    box_of((const uint32_t *const *)w, n, box);
    for (k = 0; k < n; k++)
    {
        own[k] = (const uint32_t *)((const char *)w[k] + made);
    }
    missing = find_corners(l, own, n, found);
    for (k = 0; k < n; k++)
    {
        double x, y, dx, dy;

        if (found[k] >= 0)
        {
            if (back(found[k], &x, &y, &dx, &dy) == 0)
            {
                found[k] = -2; /* goes with the others */
                missing++;
                continue;
            }
            x = cut_as(x, (int16_t)now->point[found[k]].word);
            y = cut_as(y, (int16_t)(now->point[found[k]].word >> 16));
            x += (int16_t)*w[k] - (int16_t)now->point[found[k]].word;
            y += (int16_t)(*w[k] >> 16) - (int16_t)(now->point[found[k]].word >> 16);
            *w[k] = packed(x, y);
            sx += dx;
            sy += dy;
            some++;
        }
    }
    for (k = 0; missing && k < n; k++)
    {
        int x = (int16_t)*w[k], y = (int16_t)(*w[k] >> 16), best;

        if (found[k] >= 0)
        {
            continue;
        }
        best = found[k] == -2 ? -1 : nearest_point(l, x, y, box);
        if (best >= 0)
        {
            double qx, qy, dx, dy, s = back(best, &qx, &qy, &dx, &dy);

            if (s == 0)
            {
                continue;
            }
            s = s > 2 ? 2 : s < 0.5 ? 0.5 : s;
            *w[k] = packed(qx + (x + 0.5 - (qx - dx)) * s, qy + (y + 0.5 - (qy - dy)) * s);
        }
        else if (some > 0)
        {
            *w[k] = packed(x + 0.5 + sx / some, y + 0.5 + sy / some);
        }
    }
}

/* the point that a sprite is at, or around, or -1 */
static int find_sprite(const Link *l, uint32_t xy, int w, int h)
{
    int i = find_word(l, xy, -1, NULL), first = l->group;
    int cx = (int16_t)xy + w / 2, cy = (int16_t)(xy >> 16) + h / 2;

    if (first < l->end - GROUP)
    {
        first = l->end - GROUP;
    }
    if (i < 0)
    {
        for (i = l->end - 1; i >= first; i--)
        {
            int px = (int16_t)now->point[i].word, py = (int16_t)(now->point[i].word >> 16);

            if (abs(px - cx) <= 2 && abs(py - cy) <= 2)
            {
                return i;
            }
        }
        return -1;
    }
    return i;
}

static void move_sprite(const Link *l, uint32_t *xy, int w, int h)
{
    int i = find_sprite(l, *xy, w, h);
    double x, y, dx, dy;

    if (i < 0)
    {
        return;
    }
    if (back(i, &x, &y, &dx, &dy) == 0)
    {
        return;
    }
    *xy = packed((int16_t)*xy + 0.5 + dx, (int16_t)(*xy >> 16) + 0.5 + dy);
}

/* how the primitive was put in the ordering table, or NULL */
static const Link *link_of(const void *prim)
{
    int k;

    for (k = link_hash[hash_of(prim, WORD_HASH)]; k >= 0; k = links[k].next)
    {
        if (links[k].prim == prim)
        {
            return &links[k];
        }
    }
    return NULL;
}

static const int sizes[4] = {0, 1, 8, 16}; /* of sprites */

/* moves what is in the packet of a primitive; 0: nothing in it moves */
int psx_tween_prim(const void *prim, uint32_t *w, int len)
{
    const Link *l = link_of(prim);
    ptrdiff_t made = (const char *)prim + 4 - (const char *)w;
    int i = 0, k;

    if (!shown || l == NULL || l->task < 0 || l->end == now->task[l->task].points)
    {
        return 0;
    }
    while (i < len)
    {
        uint32_t op = w[i] >> 24;
        uint32_t *at[64];
        int n = 0, step;

        if (op >= 0x20 && op < 0x40)
        {
            int count = op & 0x08 ? 4 : 3;

            step = 1 + ((op & 0x04) != 0) + ((op & 0x10) != 0);
            for (n = 0; n < count && i + 1 + n * step < len; n++)
            {
                at[n] = &w[i + 1 + n * step];
            }
            move_corners(l, at, n, made);
            i += 1 + count * step - ((op & 0x10) != 0);
        }
        else if (op >= 0x40 && op < 0x60)
        {
            step = 1 + ((op & 0x10) != 0);
            for (k = i + 1; k < len && n < 64; k += step)
            {
                if ((op & 0x08) ? (w[k - (n > 0 && step == 2)] & 0xF000F000) == 0x50005000 : n == 2)
                {
                    break;
                }
                at[n++] = &w[k];
            }
            move_corners(l, at, n, made);
            if (op & 0x08)
            {
                return 1; /* a line of many, and nothing after it */
            }
            i += 1 + 2 * step - (step == 2);
        }
        else if (op >= 0x60 && op < 0x80)
        {
            int size = op >> 3 & 3, textured = (op & 0x04) != 0;

            if (i + 1 + textured + (size == 0) < len)
            {
                uint32_t wh = size == 0 ? w[i + 2 + textured] : (uint32_t)(sizes[size] | sizes[size] << 16);

                move_sprite(l, &w[i + 1], wh & 0x3FF, wh >> 16 & 0x1FF);
            }
            i += 2 + textured + (size == 0);
        }
        else
        {
            i += op == 0x02 ? 3 : op == 0x80 ? 4 : 1;
        }
    }
    return 1;
}

/* ---- exact places ---- */

/* the place on the screen of what is at `at` from the camera, with its depth */
static void exact_at(PsxExact *e, const Place *p, const double at[3])
{
    double z = at[2] > -1.0 / 64 && at[2] < 1.0 / 64 ? (at[2] < 0 ? -1.0 / 64 : 1.0 / 64) : at[2];

    e->x = (float)(p->x + at[0] * p->h / z);
    e->y = (float)(p->y + at[1] * p->h / z);
    e->z = (float)z;
}

/* the same for point i, half a step before with `half` */
static void exact_point(PsxExact *e, int i, int half)
{
    const Point *q = &now->point[i];
    double at[3], old[3];
    int j;

    e->x = q->x;
    e->y = q->y;
    e->z = q->at[2];
    if (half)
    {
        for (j = 0; j < 3; j++)
        {
            at[j] = q->at[j];
        }
        half_place(i, at, old);
        exact_at(e, &now->place[q->place], old);
    }
}

/* Where something beside point i is, which the game placed there by whole pixels: it has the size that
 * goes with the depth. Returns 0 if the point is too near for that. */
static int exact_beside(PsxExact *e, int i, uint32_t word, int half)
{
    const Point *q = &now->point[i];
    int px = (int16_t)q->word, py = (int16_t)(q->word >> 16);
    double size;

    exact_point(e, i, half);
    if (q->at[2] * 2 <= now->place[q->place].h || e->z * 2 <= now->place[q->place].h || px <= -1024 || px >= 1023 ||
        py <= -1024 || py >= 1023)
    {
        return 0;
    }
    size = q->at[2] / e->z;
    size = size > 2 ? 2 : size < 0.5 ? 0.5 : size;
    e->x += (float)(((int16_t)word - px) * size);
    e->y += (float)(((int16_t)(word >> 16) - py) * size);
    return 1;
}

/* the exact places of a polygon's corners; made: as the game has them, w: where they are drawn from */
static void exact_corners(const Link *l, const uint32_t *const made[], uint32_t *const w[], int n, int half)
{
    PsxExact e[4], first;
    int found[4], box[4], k, all = 1, missing, some = -1, tiles;

    for (k = 0; k < n; k++)
    {
        all &= psx_exact_load(made[k], *made[k], &e[k]);
    }
    if (all && !half)
    {
        for (k = 0; k < n && w[k] != made[k]; k++)
        {
            e[k].word = *w[k];
            psx_exact_store(w[k], *w[k], &e[k]);
        }
        return;
    }
    if (l != NULL)
    {
        missing = find_corners(l, made, n, found);
        for (k = 0; k < n; k++)
        {
            some = found[k] >= 0 ? found[k] : some;
        }
    }
    if (l == NULL)
    {
        all = 0;
    }
    else if (all)
    {
        /* they have their places, and only move: with the points they are, or that are beside them */
        for (k = 0; k < n; k++)
        {
            int i = found[k] >= 0 ? found[k] : some >= 0 ? some : l->end - 1;
            const Place *p = &now->place[now->point[i].place];
            double at[3], old[3];

            at[0] = (e[k].x - p->x) * e[k].z / p->h;
            at[1] = (e[k].y - p->y) * e[k].z / p->h;
            at[2] = e[k].z;
            half_place(i, at, old);
            exact_at(&e[k], p, old);
        }
    }
    else if (missing == 0)
    {
        for (k = 0; k < n; k++)
        {
            exact_point(&e[k], found[k], half);
        }
        all = 1;
    }
    else
    {
        /* something flat that is around a point */
        box_of(made, n, box);
        all = 1;
        for (k = 0; k < n && all; k++)
        {
            int i = found[k] >= 0 ? found[k] : nearest_point(l, (int16_t)*made[k], (int16_t)(*made[k] >> 16), box);

            i = i < 0 ? some : i;
            all = i >= 0 && exact_beside(&e[k], i, *made[k], half);
        }
        for (k = 1; k < n && all; k++)
        {
            e[k].z = e[0].z;
        }
    }
    tiles = psx_exact_load(made[0], *made[0], &first) && (first.scale == PSX_EXACT_TILES || first.scale == PSX_EXACT_BODY) ? first.scale : 0;
    for (k = 0; k < n; k++)
    {
        e[k].word = *w[k];
        e[k].scale = tiles; /* the order of the game's own list is right */
        e[k].ok = all;
        psx_exact_store(w[k], *w[k], &e[k]);
    }
}

/* Gives what is in the packet of a primitive its exact places (exact.c). made: its words; w: those that
 * are drawn, the same or psx_tween_prim's; half: for the picture in between. */
void psx_tween_exact(const void *prim, const uint32_t *made, uint32_t *w, int len, int half)
{
    const Link *l = shown ? link_of(prim) : NULL;
    int i = 0;

    if (l != NULL && (l->task < 0 || l->end == now->task[l->task].points))
    {
        l = NULL;
    }
    half = half && l != NULL;
    while (i < len)
    {
        uint32_t op = w[i] >> 24;

        if (op >= 0x20 && op < 0x40)
        {
            int count = op & 0x08 ? 4 : 3, step = 1 + ((op & 0x04) != 0) + ((op & 0x10) != 0), n;
            const uint32_t *from[4];
            uint32_t *to[4];

            if (i + 1 + (count - 1) * step >= len)
            {
                return;
            }
            for (n = 0; n < count; n++)
            {
                from[n] = &made[i + 1 + n * step];
                to[n] = &w[i + 1 + n * step];
            }
            exact_corners(l, from, to, count, half);
            i += 1 + count * step - ((op & 0x10) != 0);
        }
        else if (op >= 0x40 && op < 0x60)
        {
            if (op & 0x08)
            {
                return;
            }
            i += 3 + ((op & 0x10) != 0);
        }
        else if (op >= 0x60 && op < 0x80)
        {
            int size = op >> 3 & 3, textured = (op & 0x04) != 0, p = -1;
            PsxExact e;

            if (i + 1 + textured + (size == 0) >= len)
            {
                return;
            }
            if (l != NULL)
            {
                uint32_t wh = size == 0 ? w[i + 2 + textured] : (uint32_t)(sizes[size] | sizes[size] << 16);

                p = find_sprite(l, made[i + 1], wh & 0x3FF, wh >> 16 & 0x1FF);
            }
            e.ok = 0;
            if (p >= 0)
            {
                const Point *q = &now->point[p];

                exact_point(&e, p, half);
                e.x += (int16_t)made[i + 1] - (int16_t)q->word;
                e.y += (int16_t)(made[i + 1] >> 16) - (int16_t)(q->word >> 16);
                e.ok = q->at[2] * 2 > now->place[q->place].h && e.z * 2 > now->place[q->place].h;
            }
            e.word = w[i + 1];
            e.scale = 0;
            psx_exact_store(&w[i + 1], w[i + 1], &e);
            i += 2 + textured + (size == 0);
        }
        else
        {
            i += op == 0x02 ? 3 : op == 0x80 ? 4 : 1;
        }
    }
}
