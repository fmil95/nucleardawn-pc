/* PC replacement for the PsyQ <rand.h> (port/src/psx/libc.c). */
#ifndef PSX_RAND_H
#define PSX_RAND_H
#include "psxapi.h"
PSX_DECLS_BEGIN
PSXAPI int psx_rand(void);
PSXAPI void psx_srand(unsigned int seed);
PSX_DECLS_END
#endif
