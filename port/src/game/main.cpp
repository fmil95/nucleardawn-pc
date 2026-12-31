/* nucleardawn.exe: starts the host (psx.dll) with the game's own main(). */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "nd_glue.h"
#include "psxpc.h"

extern "C" char __ImageBase; /* the start of this executable, from the linker */

extern "C" unsigned char nd_scratchpad[];
extern "C" int game_main(void);
extern "C" void nd_wide_start(void); /* wide.c */

/* libcd's flag that a sector interrupt came while the MDEC was writing.
 * Sectors are taken as they come here, so it stays 0. */
extern "C" unsigned long StCdIntrFlag = 0;

/* The program's list of constructors, that its __main called: the frame timer and the places of the map */
extern "C" void func_8002E60C();
extern "C" void func_800B1E7C();

static void run(void)
{
    const IMAGE_DOS_HEADER *dos = (const IMAGE_DOS_HEADER *)&__ImageBase;

    psx_tween_memory(&__ImageBase, ((const IMAGE_NT_HEADERS *)(&__ImageBase + dos->e_lfanew))->OptionalHeader.SizeOfImage,
                     nd_scratchpad);
    nd_start_data();
    nd_wide_start();
    if (setjmp(nd_restart) != 0)
    {
        nd_restart_data();
        psx_tween_stop();
        nd_wide_start();
    }
    func_8002E60C();
    func_800B1E7C();
    game_main();
}

int main(int argc, char **argv)
{
    return psx_main(argc, argv, run, &__ImageBase);
}
