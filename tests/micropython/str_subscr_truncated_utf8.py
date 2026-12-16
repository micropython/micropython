# Test indexing a string ending with a truncated multi-byte UTF-8 lead byte.
exec(b's = "' + b"a" * 14 + b'\xf0"\nprint(len(s[-1]))\n')
