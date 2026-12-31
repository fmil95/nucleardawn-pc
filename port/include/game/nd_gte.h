/*
 * nd_gte.h: what the decomp's include/gte_ext.h has in PS1 assembly, the
 * registers of the GTE one by one, on the native geometry engine of psx.dll.
 */
#ifndef ND_GTE_H
#define ND_GTE_H

#include <inline_c.h>

#define ND_MFC2(to, r) ((to) = psx_gte_mfc2(r))
#define ND_CFC2(to, r) ((to) = psx_gte_cfc2(r))
#define ND_MTC2(from, r) psx_gte_mtc2(r, (unsigned long)(from))
#define ND_CTC2(from, r) psx_gte_ctc2(r, (unsigned long)(from))
#define ND_WORD(p, i) (((unsigned long*)(p))[i])

#define gte_ldVXY0(r0) ND_MTC2(r0, 0)
#define gte_ldVZ0(r0) ND_MTC2(r0, 1)
#define gte_ldVXY1(r0) ND_MTC2(r0, 2)
#define gte_ldVZ1(r0) ND_MTC2(r0, 3)
#define gte_ldVXY2(r0) ND_MTC2(r0, 4)
#define gte_ldVZ2(r0) ND_MTC2(r0, 5)
#define gte_ldV0(r0, r1) (ND_MTC2(r0, 0), ND_MTC2(r1, 1))
#define gte_ldV1(r0, r1) (ND_MTC2(r0, 2), ND_MTC2(r1, 3))
#define gte_ldV2(r0, r1) (ND_MTC2(r0, 4), ND_MTC2(r1, 5))
#define gte_ldRGB(r0) ND_MTC2(r0, 6)
#define gte_ldIR(r0, r1, r2) (ND_MTC2(r0, 9), ND_MTC2(r1, 10), ND_MTC2(r2, 11))

#define gte_getTRX(r0) ND_CFC2(r0, 5)
#define gte_getTRY(r0) ND_CFC2(r0, 6)
#define gte_getTRZ(r0) ND_CFC2(r0, 7)
#define gte_getTRZ0(r0) ND_CFC2(r0, 7)
#define gte_getTRXY(r0, r1) (ND_CFC2(r0, 5), ND_CFC2(r1, 6))
#define gte_getTR(r0, r1, r2) (ND_CFC2(r0, 5), ND_CFC2(r1, 6), ND_CFC2(r2, 7))
#define gte_getH(r0) ((r0) = (short)psx_gte_cfc2(26))
#define gte_getFC(r0, r1, r2) (ND_CFC2(r0, 21), ND_CFC2(r1, 22), ND_CFC2(r2, 23))

#define gte_getIR(r0, r1, r2) (ND_MFC2(r0, 9), ND_MFC2(r1, 10), ND_MFC2(r2, 11))
#define gte_getIR12(r0, r1) (ND_MFC2(r0, 9), ND_MFC2(r1, 10))
#define gte_getIR3(r0) ND_MFC2(r0, 11)
#define gte_getMAC(r0, r1, r2) (ND_MFC2(r0, 25), ND_MFC2(r1, 26), ND_MFC2(r2, 27))
#define gte_getMAC1(r0) ND_MFC2(r0, 25)
#define gte_getMAC2(r0) ND_MFC2(r0, 26)
#define gte_getMAC3(r0) ND_MFC2(r0, 27)
#define gte_getMAC1_now(r0) ND_MFC2(r0, 25)
#define gte_getMAC2_now(r0) ND_MFC2(r0, 26)
#define gte_getMAC3_now(r0) ND_MFC2(r0, 27)
/* these keep the exact place of a corner too (exact.c), for Stable 3D */
#define gte_getSXY0(r0) psx_gte_stsxy0(&(r0))
#define gte_getSXY1(r0) psx_gte_stsxy1(&(r0))
#define gte_getSXY2(r0) psx_gte_stsxy2(&(r0))
#define gte_getSZ0(r0) ND_MFC2(r0, 16)
#define gte_getSZ1(r0) ND_MFC2(r0, 17)
#define gte_getSZ2(r0) ND_MFC2(r0, 18)
#define gte_getSZ3(r0) ND_MFC2(r0, 19)
#define gte_getSZ1_now(r0) ND_MFC2(r0, 17)
#define gte_getSZ2_now(r0) ND_MFC2(r0, 18)
#define gte_getSZ3_now(r0) ND_MFC2(r0, 19)
#define gte_getRGB0(r0) ND_MFC2(r0, 20)
#define gte_getRGB1(r0) ND_MFC2(r0, 21)
#define gte_getRGB2(r0) ND_MFC2(r0, 22)
#define gte_getOPZ(r0) ND_MFC2(r0, 24)

#define gte_ldRot(r0, r1, r2, r3, r4) \
    (ND_CTC2(r0, 0), ND_CTC2(r1, 1), ND_CTC2(r2, 2), ND_CTC2(r3, 3), ND_CTC2(r4, 4))
#define gte_ReadRot(p) \
    (ND_CFC2(ND_WORD(p, 0), 0), ND_CFC2(ND_WORD(p, 1), 1), ND_CFC2(ND_WORD(p, 2), 2), ND_CFC2(ND_WORD(p, 3), 3), \
     ND_CFC2(ND_WORD(p, 4), 4))
#define gte_ReadRotX(p) (ND_CFC2(ND_WORD(p, 0), 0), ND_CFC2(ND_WORD(p, 1), 1), ND_CFC2(ND_WORD(p, 3), 3))
#define gte_ReadRotY(p) (ND_CFC2(ND_WORD(p, 0), 0), ND_CFC2(ND_WORD(p, 2), 2), ND_CFC2(ND_WORD(p, 3), 3))
#define gte_ReadRotZ(p) (ND_CFC2(ND_WORD(p, 1), 1), ND_CFC2(ND_WORD(p, 2), 2), ND_CFC2(ND_WORD(p, 4), 4))
#define gte_ReadTrans(p) (ND_CFC2(ND_WORD(p, 5), 5), ND_CFC2(ND_WORD(p, 6), 6), ND_CFC2(ND_WORD(p, 7), 7))
#define gte_SetGteTrans() \
    (ND_CTC2(psx_gte_mfc2(25), 5), ND_CTC2(psx_gte_mfc2(26), 6), ND_CTC2(psx_gte_mfc2(27), 7))
#define gte_MoveToTrans() gte_SetGteTrans()
#define gte_SetBackColorNow(p) (ND_CTC2(ND_WORD(p, 5), 13), ND_CTC2(ND_WORD(p, 6), 14), ND_CTC2(ND_WORD(p, 7), 15))
#define gte_ldIdentity() \
    (ND_CTC2(0x1000, 0), ND_CTC2(0, 1), ND_CTC2(0x1000, 2), ND_CTC2(0, 3), ND_CTC2(0x1000, 4), ND_CTC2(0, 5), \
     ND_CTC2(0, 6), ND_CTC2(0, 7))

/* the same commands, without the wait before */
#define gte_wait() ((void)0)
#define gte_rtpt_now() gte_rtpt()
#define gte_rtps_now() gte_rtps()
#define gte_rtv0_now() gte_rtv0()
#define gte_rtv1_now() gte_rtv1()
#define gte_rtv2_now() gte_rtv2()
#define gte_rtir_wait() gte_rtir()
#define gte_nclip_now() gte_nclip()
#define gte_ncs_now() gte_ncs()
#define gte_nct_now() gte_nct()
#define gte_nccs_now() gte_nccs()
#define gte_ncct_now() gte_ncct()
#define gte_ldv3c_wait(p) gte_ldv3c(p)

#define gte_ldSXY(a, b, c) psx_exact_ldsxy3(a, b, c)
#define gte_ldsxy0_mem(p) \
    do                                                 \
    {                                                  \
        PsxExact exact_;                               \
        ND_MTC2(ND_WORD(p, 0), 12);                    \
        psx_exact_load(p, ND_WORD(p, 0), &exact_);     \
        psx_exact_mtc2(12, &exact_);                   \
    } while (0)
#define gte_stsz1(p) ND_MFC2(ND_WORD(p, 0), 17)
#define gte_stsz2(p) ND_MFC2(ND_WORD(p, 0), 18)
#define gte_strgb_0(p) ND_MFC2(ND_WORD(p, 1), 22)
#define gte_strgb_g4(p) ND_MFC2(ND_WORD(p, 7), 22)
#define gte_strgb_gt4(p) ND_MFC2(ND_WORD(p, 10), 22)

#endif /* ND_GTE_H */
