/*
    ROMFS partition 0: the last 24MiB of the external flash, after the filesystem.
    This is used after the common linker script in LD_FILES.
*/

_micropy_hw_romfs_part0_start = 0x76800000;
_micropy_hw_romfs_part0_size = 24M;
