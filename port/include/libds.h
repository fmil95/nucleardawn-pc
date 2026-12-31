/*
 * PC replacement for the PsyQ <libds.h>: the queued CD library. It is native,
 * on the same drive as <libcd.h> (port/src/psx/libds.c, cd.c).
 */
#ifndef PSX_LIBDS_H
#define PSX_LIBDS_H

#include "libcd.h"

PSX_DECLS_BEGIN

#define DslModeStream CdlModeStream
#define DslModeStream2 CdlModeStream2
#define DslModeSpeed CdlModeSpeed
#define DslModeRT CdlModeRT
#define DslModeSize1 CdlModeSize1
#define DslModeSize0 CdlModeSize0
#define DslModeSF CdlModeSF
#define DslModeRept CdlModeRept
#define DslModeAP CdlModeAP
#define DslModeDA CdlModeDA
#define DslStatPlay CdlStatPlay
#define DslStatSeek CdlStatSeek
#define DslStatRead CdlStatRead
#define DslStatShellOpen CdlStatShellOpen
#define DslStatSeekError CdlStatSeekError
#define DslStatStandby CdlStatStandby
#define DslStatError CdlStatError
#define DslNop CdlNop
#define DslSetloc CdlSetloc
#define DslPlay CdlPlay
#define DslForward CdlForward
#define DslBackward CdlBackward
#define DslReadN CdlReadN
#define DslStandby CdlStandby
#define DslStop CdlStop
#define DslPause CdlPause
#define DslMute CdlMute
#define DslDemute CdlDemute
#define DslSetfilter CdlSetfilter
#define DslSetmode CdlSetmode
#define DslGetparam CdlGetparam
#define DslGetlocL CdlGetlocL
#define DslGetlocP CdlGetlocP
#define DslGetTN CdlGetTN
#define DslGetTD CdlGetTD
#define DslSeekL CdlSeekL
#define DslSeekP CdlSeekP
#define DslReadS CdlReadS
#define DslNoIntr CdlNoIntr
#define DslDataReady CdlDataReady
#define DslComplete CdlComplete
#define DslAcknowledge CdlAcknowledge
#define DslDataEnd CdlDataEnd
#define DslDiskError CdlDiskError

/* DsSystemStatus */
#define DslReady 1
#define DslBusy  2
#define DslNoCD  3
/* DsGetDiskType */
#define DslStatNoDisk  1
#define DslOtherFormat 2
#define DslCdromFormat 4

typedef CdlCB DslCB;
typedef CdlLOC DslLOC;
typedef CdlATV DslATV;
typedef CdlFILE DslFILE;
typedef CdlFILTER DslFILTER;
typedef void (*DslRCB)(u_char, u_char *, u_long *);

PSXAPI int DsInit(void);
PSXAPI int DsReset(void);
PSXAPI void DsFlush(void);
PSXAPI int DsCommand(u_char com, u_char *param, DslCB func, int count);
PSXAPI int DsPacket(u_char mode, DslLOC *pos, u_char com, DslCB func, int count);
PSXAPI int DsControl(u_char com, u_char *param, u_char *result);
PSXAPI int DsControlB(u_char com, u_char *param, u_char *result);
PSXAPI int DsMix(DslATV *vol);
PSXAPI int DsPosToInt(DslLOC *p);
PSXAPI DslFILE *DsSearchFile(DslFILE *fp, char *name);
PSXAPI int DsReadFile(char *file, u_long *addr, int nbyte);
PSXAPI int DsReadSync(u_char *result);
PSXAPI int DsRead2(DslLOC *pos, int mode);

PSXAPI DslLOC *DsIntToPos(int i, DslLOC *p);
PSXAPI u_char DsStatus(void);
PSXAPI int DsSystemStatus(void);
PSXAPI int DsQueueLen(void);
PSXAPI int DsGetDiskType(void);
PSXAPI int DsGetSector(void *madr, int size);
PSXAPI int DsStartReadySystem(DslRCB func, int count);
PSXAPI void DsEndReadySystem(void);
PSXAPI int DsReadySystemMode(int mode);
PSXAPI DslCB DsReadCallback(DslCB func);
PSXAPI int DsSetDebug(int level);

PSX_DECLS_END

#endif /* PSX_LIBDS_H */
