# Timestamps too large for struct tm must raise, not crash.

try:
    import time

    time.gmtime
    time.localtime
except (ImportError, AttributeError):
    print("SKIP")
    raise SystemExit

for func in (time.gmtime, time.localtime):
    try:
        func(1 << 62)
    except OverflowError:
        print("OverflowError")
