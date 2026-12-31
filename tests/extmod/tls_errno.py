# Test that an error from the stream under a TLS socket is raised as its errno.

try:
    import errno, io, tls

    io.IOBase
except (ImportError, AttributeError):
    print("SKIP")
    raise SystemExit


# A stream that fails with ECONNRESET, on writing or on reading.
class Stream(io.IOBase):
    def __init__(self, fail_write):
        self.fail_write = fail_write

    def write(self, buf):
        return -errno.ECONNRESET if self.fail_write else len(buf)

    def readinto(self, buf):
        return -errno.ECONNRESET

    def ioctl(self, req, arg):
        return 0


def test(func, *args):
    try:
        func(*args)
        print("no error")
    except OSError as er:
        print(er.errno == errno.ECONNRESET)


ctx = tls.SSLContext(tls.PROTOCOL_TLS_CLIENT)
ctx.verify_mode = tls.CERT_NONE

for fail_write in (True, False):
    print("fail_write", fail_write)

    # Handshake in wrap_socket.
    test(ctx.wrap_socket, Stream(fail_write))

    # Handshake deferred to the first read or write.  The second call returns the
    # stored error.
    for op, arg in (("read", 1), ("write", b"x")):
        s = ctx.wrap_socket(Stream(fail_write), do_handshake_on_connect=False)
        test(getattr(s, op), arg)
        test(getattr(s, op), arg)
