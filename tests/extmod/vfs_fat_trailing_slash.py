# requires: slice

# Test VfsFat with paths that end in a directory separator.

try:
    import os, vfs

    vfs.VfsFat
except (ImportError, AttributeError):
    print("SKIP")
    raise SystemExit


class RAMBDev:
    SEC_SIZE = 512

    def __init__(self, blocks):
        self.data = bytearray(blocks * self.SEC_SIZE)

    def readblocks(self, n, buf):
        addr = n * self.SEC_SIZE
        buf[:] = self.data[addr : addr + len(buf)]

    def writeblocks(self, n, buf):
        addr = n * self.SEC_SIZE
        self.data[addr : addr + len(buf)] = buf

    def ioctl(self, op, arg):
        if op == 4:  # MP_BLOCKDEV_IOCTL_BLOCK_COUNT
            return len(self.data) // self.SEC_SIZE
        if op == 5:  # MP_BLOCKDEV_IOCTL_BLOCK_SIZE
            return self.SEC_SIZE


try:
    bdev = RAMBDev(50)
except MemoryError:
    print("SKIP")
    raise SystemExit

vfs.VfsFat.mkfs(bdev)
fs = vfs.VfsFat(bdev)

# mkdir, stat, chdir and ilistdir with a trailing separator.
fs.mkdir("/dir/")
fs.mkdir("dir/sub//")
print(fs.stat("/dir/")[0] == 0x4000)
print(fs.stat("dir/sub/")[0] == 0x4000)
print(list(fs.ilistdir("/dir/")))
fs.chdir("/dir/")
print(fs.getcwd())
fs.chdir("/")

# rename with trailing separators.
fs.rename("/dir/sub/", "/dir/sub2/")
print(list(fs.ilistdir("dir/")))

# rmdir with a trailing separator.
fs.rmdir("/dir/sub2/")
fs.rmdir("dir/")
print(list(fs.ilistdir("/")))

# A missing directory is still reported as missing.
try:
    fs.stat("/nodir/")
except OSError as er:
    print(er.errno)
