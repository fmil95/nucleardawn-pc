/*
 * nd_glue.cpp: the overlays, the memory that the game uses by address
 * (port/include/game/nd_pc.h), and the few variables that no source of the
 * decompilation has.
 */
#include <math.h>
#include <setjmp.h>
#include <stdlib.h>
#include <string.h>

#include "psxpc.h"
#include "nd_glue.h"

#define OVERLAYS 30

typedef signed char s8;
typedef short s16;
typedef int s32;

extern "C"
{

__declspec(align(16)) unsigned char nd_low_ram[ND_LOW_RAM_SIZE];
__declspec(align(16)) unsigned char nd_heap[ND_HEAP_SIZE];
__declspec(align(256)) unsigned char nd_work[ND_WORK_SIZE];
__declspec(align(16)) unsigned char nd_scratchpad[0x400];
__declspec(align(16)) unsigned char nd_io[0x2000];

/* Made by link.py, in calls.asm. The calls of each overlay: number of the entry of nd_calls
 * and function, until -1. The data of each: where it begins and ends. */
extern void* nd_calls[];
extern int* nd_overlay_calls[OVERLAYS];
extern unsigned char* nd_overlay_data[OVERLAYS][2];

static unsigned char* clean[OVERLAYS]; /* their data as they were on the disc */
static unsigned char* clean_main;       /* and the main program's, from nd_main_begin */
extern unsigned char nd_main_begin[], nd_main_end[];

jmp_buf nd_restart;

/* The game calls a function of an overlay that is not loaded. On the PS1 that ran
 * whatever code was at the address. */
void nd_no_overlay(void)
{
    psx_log("overlay: call to a function that no loaded overlay has\n");
}

/* Their variables get the values that they have in GL.DPF: loading did that on the PS1. */
void nd_overlay_load(int slot)
{
    int n = slot - 1;

    if (n < 0 || n >= OVERLAYS)
    {
        psx_log("overlay: there is no number %d\n", n);
        return;
    }
    memcpy(nd_overlay_data[n][0], clean[n], nd_overlay_data[n][1] - nd_overlay_data[n][0]);
    for (int* call = nd_overlay_calls[n]; *call != -1; call += 2)
    {
        nd_calls[*call] = (void*)call[1];
    }
    psx_log("overlay: gl_%02d\n", n);
}

/* The program of the other disc is the same one. It starts with the variables as they were at the
 * start, but for what is left for it below the program. */
long LoadExec(char* name, unsigned long, unsigned long)
{
    psx_insert_disc(strchr(name, '\\'));
    longjmp(nd_restart, 1);
}

/* ---- variables --------------------------------------------------------------- */

/* the libraries' message of a file that is not there */
extern const char D_8001280C[] = "Overlay File Open fault\n";

} /* extern "C" */

/* the first quarter of the sine, of the PS1's libgte */
s16 D_800C8C08[1025];

/* the pictures of the boot, two of them in two halves: read from the disc */
u_long D_800D9818[0x4220 / 4];
u_long D_800DDA38[0x4220 / 4];
u_long D_800E1C58[0x22B8 / 4];

/* of functions, next to variables that the sources have */
struct StageEnemy
{
    int unused;
} D_FFFFFFFF; /* the end of a list */
class PictureShow* D_800D5118;
u_long* D_800D511C;
s16 D_800D8496;
s16 D_800D84AA;
s8 D_800D84F9;
s8 D_800D84FA;
s32 D_800D88A4; /* of the library for the drive: it lost data */

class Task
{
public:
    virtual s32 Update();
};

/* The PS1's compiler had its function for pure virtual ones here */
s32 Task::Update()
{
    psx_log("task: no Update\n");
    return 0;
}

void nd_start_data(void)
{
    static const struct
    {
        unsigned int offset;
        void* to;
        unsigned int size;
    } pictures[] = {
        { 0xC7F18, D_800D9818, sizeof(D_800D9818) },
        { 0xC7F18 + 0x4220, D_800DDA38, sizeof(D_800DDA38) },
        { 0xC7F18 + 0x8440, D_800E1C58, sizeof(D_800E1C58) },
    };

    for (int i = 0; i <= 1024; i++)
    {
        D_800C8C08[i] = (s16)floor(sin(i * 3.14159265358979323846 / 2048.0) * 4096.0 + 0.5);
    }
    for (int i = 0; i < 3; i++)
    {
        if (!psx_read_disc_file("\\SLUS_011.51;1", pictures[i].offset, pictures[i].to, pictures[i].size) &&
            !psx_read_disc_file("\\SLUS_011.57;1", pictures[i].offset, pictures[i].to, pictures[i].size))
        {
            psx_fatal("The pictures of the start cannot be read from the disc image. It has to be Covert Ops: "
                      "Nuclear Dawn's American version (SLUS-01151 and SLUS-01157).");
        }
    }
    for (int i = 0; i < OVERLAYS; i++)
    {
        size_t size = nd_overlay_data[i][1] - nd_overlay_data[i][0];

        clean[i] = (unsigned char*)malloc(size + 1);
        memcpy(clean[i], nd_overlay_data[i][0], size);
    }
    clean_main = (unsigned char*)malloc(nd_main_end - nd_main_begin);
    memcpy(clean_main, nd_main_begin, nd_main_end - nd_main_begin);
    psx_spu_attach(&nd_io[0xC00]);
}

void nd_restart_data(void)
{
    psx_restart();
    memcpy(nd_main_begin, clean_main, nd_main_end - nd_main_begin);
    memset(nd_io, 0, sizeof(nd_io));
}
