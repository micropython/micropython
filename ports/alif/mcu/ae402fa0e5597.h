// Memory map of the Alif Ensemble E4 (AE402FA0E5597), used by the linker script
// and the MPU configuration, so it must only contain defines.
//
// E4 uses SHARED_MEM_CTRL by default, where SRAM0 and SRAM1 are contiguous,
// instead of the legacy mapping hard-coded in the Alif DFP.  E4 has no SRAM6-9,
// so the Open-AMP shared memory is carved out of the end of SRAM1, and SRAM1
// excludes it so that their MPU regions don't overlap.

#define MP_ALIF_MRAM_BASE      (0x80000000)
#define MP_ALIF_MRAM_SIZE      (0x00580000)
#define MP_ALIF_MRAM_BL_BASE   (0x80000000)
#define MP_ALIF_MRAM_BL_SIZE   (0x00020000)
#define MP_ALIF_MRAM_HP_BASE   (0x80020000)
#define MP_ALIF_MRAM_HP_SIZE   (0x00300000)
#define MP_ALIF_MRAM_HE_BASE   (0x80320000)
#define MP_ALIF_MRAM_HE_SIZE   (0x0015E000)
#define MP_ALIF_MRAM_FS_BASE   (0x8047E000)
#define MP_ALIF_MRAM_FS_SIZE   (0x00100000)
#define MP_ALIF_MRAM_TOC_BASE  (0x8057E000)
#define MP_ALIF_MRAM_TOC_SIZE  (0x00002000)

#define MP_ALIF_ITCM_BASE      (0x00000000)
#define MP_ALIF_ITCM_SIZE      (0x00040000)
#define MP_ALIF_DTCM_BASE      (0x20000000)
#ifdef CORE_M55_HP
#define MP_ALIF_DTCM_SIZE      (0x00100000)
#else
#define MP_ALIF_DTCM_SIZE      (0x00040000)
#endif

#define MP_ALIF_SRAM0_BASE     (0x02000000)
#define MP_ALIF_SRAM0_SIZE     (0x00400000)
#define MP_ALIF_SRAM1_BASE     (0x02400000)
#define MP_ALIF_SRAM1_SIZE     (0x003F0000)
#define MP_ALIF_OPENAMP_SHM_BASE (0x027F0000)
#define MP_ALIF_OPENAMP_SHM_SIZE (0x00010000)
