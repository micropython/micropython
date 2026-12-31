# requires: slice
# Test for VfsFat using a RAM device, stat of an entry with an invalid month

try:
    import vfs

    vfs.VfsFat
except (ImportError, AttributeError):
    print("SKIP")
    raise SystemExit


class RAMBlockDevice:
    ERASE_BLOCK_SIZE = 512

    def __init__(self, blocks):
        self.data = bytearray(blocks * self.ERASE_BLOCK_SIZE)

    def readblocks(self, block, buf):
        addr = block * self.ERASE_BLOCK_SIZE
        for i in range(len(buf)):
            buf[i] = self.data[addr + i]

    def writeblocks(self, block, buf):
        addr = block * self.ERASE_BLOCK_SIZE
        for i in range(len(buf)):
            self.data[addr + i] = buf[i]

    def ioctl(self, op, arg):
        if op == 4:  # block count
            return len(self.data) // self.ERASE_BLOCK_SIZE
        if op == 5:  # block size
            return self.ERASE_BLOCK_SIZE


# Set the modification time of a directory entry to 00:00:00 on day 1 of the
# given month of 1980, in the block device behind an unmounted volume.
def set_month(bdev, name, month):
    entry = bdev.data.find(name)
    bdev.data[entry + 22 : entry + 26] = bytes([0, 0, (month << 5 | 1) & 0xFF, month >> 3])


def test(bdev, vfs_class):
    print("test", vfs_class)

    vfs_class.mkfs(bdev)
    fs = vfs_class(bdev)
    fs.open("JAN", "wt").close()
    fs.open("TEST", "wt").close()
    fs.umount()

    set_month(bdev, b"JAN        ", 1)

    # The month field is 4 bits wide, and 0 and 13-15 name no month: stat
    # must give them the time of January.
    for month in (0, 13, 14, 15):
        set_month(bdev, b"TEST       ", month)
        fs = vfs_class(bdev)
        print(month, fs.stat("TEST")[8] == fs.stat("JAN")[8])
        fs.umount()


bdev = RAMBlockDevice(50)
test(bdev, vfs.VfsFat)
