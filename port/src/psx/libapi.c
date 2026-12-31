/*
 * libapi.c: BIOS services: events, root counters, critical sections.
 * The controller functions are in pad.c, the memory card ones in card.c.
 */
#include <string.h>

#include "libapi.h"
#include "libds.h"
#include "psx_internal.h"

extern volatile long psx_critical;

/* ---- critical sections: interrupts are held back inside --------------- */

int EnterCriticalSection(void)
{
    psx_critical++;
    return 1;
}

void ExitCriticalSection(void)
{
    if (psx_critical > 0)
    {
        psx_critical--;
    }
}

void FlushCache(void)
{
}

long Exec(struct EXEC *exec, long argc, char **argv)
{
    psx_fatal("Exec() is not supported: executables are loaded as overlays");
}

void InitHeap(unsigned long *head, unsigned long size)
{
}

/* ---- malloc3 ----------------------------------------------------------------
 * The first gap that is large enough, in the memory that the game gives. */

typedef struct Block
{
    unsigned size; /* with this header; bit 0: it is taken */
    unsigned magic;
} Block;

#define BLOCK_MAGIC 0x334C414D

static unsigned char *heap3, *heap3_end;

void InitHeap3(unsigned long *head, unsigned long size)
{
    heap3 = (unsigned char *)(((uintptr_t)head + 7) & ~(uintptr_t)7);
    heap3_end = heap3 + ((size - (heap3 - (unsigned char *)head)) & ~7u);
    ((Block *)heap3)->size = (unsigned)(heap3_end - heap3);
    ((Block *)heap3)->magic = BLOCK_MAGIC;
}

void *malloc3(unsigned size)
{
    unsigned char *p = heap3;

    size = (size + sizeof(Block) + 7) & ~7u;
    while (p < heap3_end)
    {
        Block *b = (Block *)p;

        if (b->magic != BLOCK_MAGIC)
        {
            psx_fatal("The game's heap is damaged at %p", (void *)p);
        }
        if (!(b->size & 1))
        {
            /* the free ones after it are one with it */
            while (p + b->size < heap3_end && !(((Block *)(p + b->size))->size & 1))
            {
                b->size += ((Block *)(p + b->size))->size;
            }
            if (b->size >= size)
            {
                if (b->size - size >= 2 * sizeof(Block))
                {
                    Block *rest = (Block *)(p + size);

                    rest->size = b->size - size;
                    rest->magic = BLOCK_MAGIC;
                    b->size = size;
                }
                b->size |= 1;
                return b + 1;
            }
        }
        p += b->size & ~1u;
    }
    psx_log("malloc3: no room for %u bytes\n", size);
    return NULL;
}

void free3(void *p)
{
    Block *b = (Block *)p - 1;

    if ((unsigned char *)p <= heap3 || (unsigned char *)p >= heap3_end || b->magic != BLOCK_MAGIC || !(b->size & 1))
    {
        psx_log("free3: %p is no block\n", p);
        return;
    }
    b->size &= ~1u;
}

/* ---- events ------------------------------------------------------------------ */

#define MAX_EVENTS 32

typedef struct
{
    unsigned long desc;
    long spec;
    long mode;
    long (*func)();
    volatile long state;
    int used;
} Event;

static Event events[MAX_EVENTS];

long OpenEvent(unsigned long desc, long spec, long mode, long (*func)())
{
    int i;

    for (i = 0; i < MAX_EVENTS; i++)
    {
        if (!events[i].used)
        {
            events[i].used = 1;
            events[i].desc = desc;
            events[i].spec = spec;
            events[i].mode = mode;
            events[i].func = func;
            events[i].state = EvStWAIT;
            return (long)(0xF1000000 | i);
        }
    }
    return -1;
}

static Event *find(long ev)
{
    int i = ev & 0xFFFF;

    if ((ev & 0xFF000000) != 0xF1000000 || i >= MAX_EVENTS || !events[i].used)
    {
        return NULL;
    }
    return &events[i];
}

long CloseEvent(long ev)
{
    Event *e = find(ev);

    if (e != NULL)
    {
        e->used = 0;
    }
    return 1;
}

long EnableEvent(long ev)
{
    Event *e = find(ev);

    if (e != NULL && e->state == EvStWAIT)
    {
        e->state = EvStACTIVE;
    }
    return 1;
}

long DisableEvent(long ev)
{
    Event *e = find(ev);

    if (e != NULL)
    {
        e->state = EvStWAIT;
    }
    return 1;
}

/* Returns 1 (and re-arms the event) if it was delivered since the last test. */
long TestEvent(long ev)
{
    Event *e = find(ev);

    psx_safe_point();
    if (e != NULL && e->state == EvStALREADY)
    {
        e->state = EvStACTIVE;
        return 1;
    }
    return 0;
}

static int delivered(void *ev)
{
    Event *e = (Event *)ev;
    return e->state == EvStALREADY;
}

long WaitEvent(long ev)
{
    Event *e = find(ev);

    if (e == NULL)
    {
        return 0;
    }
    psx_park_until(delivered, e);
    e->state = EvStACTIVE;
    return 1;
}

void psx_events_deliver(unsigned long desc, unsigned long spec)
{
    int i;

    for (i = 0; i < MAX_EVENTS; i++)
    {
        Event *e = &events[i];
        if (e->used && e->desc == desc && (unsigned long)e->spec == spec)
        {
            if (e->mode == EvMdINTR && e->func != NULL && e->state == EvStACTIVE)
            {
                e->func();
            }
            else
            {
                e->state = EvStALREADY;
            }
        }
    }
}

void DeliverEvent(unsigned long desc, unsigned long spec)
{
    psx_events_deliver(desc, spec);
}

void UnDeliverEvent(unsigned long desc, unsigned long spec)
{
    int i;

    for (i = 0; i < MAX_EVENTS; i++)
    {
        if (events[i].used && events[i].desc == desc && (unsigned long)events[i].spec == spec &&
            events[i].state == EvStALREADY)
        {
            events[i].state = EvStACTIVE;
        }
    }
}

/* ---- root counters ----------------------------------------------------------------- */

static const double rcnt_rate[3] = {
    53693175.0 / 8.0, /* 0: pixel clock (approximate) */
    15734.0,          /* 1: horizontal blanks */
    33868800.0 / 8.0, /* 2: system clock / 8 */
};
static double rcnt_base[3];
static unsigned short rcnt_target[3] = {0xFFFF, 0xFFFF, 0xFFFF};

long SetRCnt(unsigned long spec, unsigned short target, long mode)
{
    int i = spec & 0xF;

    if (i < 3)
    {
        rcnt_target[i] = target ? target : 0xFFFF;
        rcnt_base[i] = psx_time();
    }
    return 1;
}

/* The COP0 Cause register: there is no exception to describe on PC. */
long GetCr(void)
{
    return 0;
}

PSXAPI unsigned int psx_clock8(void)
{
    psx_safe_point();
    return (unsigned int)(unsigned long long)(psx_time() * rcnt_rate[2]);
}

long GetRCnt(unsigned long spec)
{
    int i = spec & 0xF;
    double ticks;

    psx_safe_point();
    if (i >= 3)
    {
        return 0;
    }
    ticks = (psx_time() - rcnt_base[i]) * rcnt_rate[i];
    return (long)((unsigned long long)ticks % ((unsigned long long)rcnt_target[i] + 1));
}

long StartRCnt(unsigned long spec)
{
    return 1;
}

long StopRCnt(unsigned long spec)
{
    return 1;
}

long ResetRCnt(unsigned long spec)
{
    int i = spec & 0xF;

    if (i < 3)
    {
        rcnt_base[i] = psx_time();
    }
    return 1;
}

void psx_restart(void)
{
    psx_etc_reset();
    psx_cd_reset();
    psx_mdec_reset();
    DsFlush();
    memset(events, 0, sizeof(events));
}
