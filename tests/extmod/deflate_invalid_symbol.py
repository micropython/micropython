# Test deflate rejects malformed stream producing negative decoded symbol.
try:
    import deflate, io
except ImportError:
    print("SKIP")
    raise SystemExit

try:
    deflate.DeflateIO(io.BytesIO(b"41466860184)7387904387904"), deflate.RAW, 8).read()
except OSError:
    print("OSError")
