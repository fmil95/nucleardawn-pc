/* What nucleardawn.exe adds to the game's own code: nd_glue.cpp. */
#ifndef ND_GLUE_H
#define ND_GLUE_H

#include <setjmp.h>

/* Before the game starts: the pictures of the boot, from the disc, and the overlays' first values */
void nd_start_data(void);


/* Where main() is called again for the program of the other disc, after nd_restart_data() */
extern "C" jmp_buf nd_restart;
void nd_restart_data(void);

#endif
