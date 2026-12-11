try:
    import btree, io
except ImportError:
    print("SKIP")
    raise SystemExit


def new_smallest_key_after_split(len1, len0):
    db = btree.open(io.BytesIO(), pagesize=512)
    db[b"1"] = b"a" * len1
    db[b"2"] = b""
    db[b"0"] = b"a" * len0
    print(len1, len0, len(db[b"0"]), len(db[b"1"]), len(db[b"2"]), list(db.keys()))
    db.close()


def long_smallest_key_after_split(len_value, len_key):
    db = btree.open(io.BytesIO(), pagesize=512)
    value = b"a" * len_value
    key = b"a" * len_key
    for i in range(3):
        db[b"bbbbbb%d" % i] = value
    db[key] = value
    print(len_value, len_key, len(db[key]), list(db.keys()) == sorted(db.keys()))
    db.close()


for delta in (-1, 0, 1):
    new_smallest_key_after_split(219 + delta, 231 + delta)

long_smallest_key_after_split(72, 224)
