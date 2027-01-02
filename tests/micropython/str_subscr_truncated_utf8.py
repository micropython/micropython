# Test indexing a string ending with a truncated multi-byte UTF-8 lead byte.
exec(b's = "' + b"a" * 14 + b'\xf0"\nprint(len(s[-1]))\n')

# An invalid lead byte elsewhere in a string is one character, as when iterating.
exec(b's = "\xf0a\xffbc"\nprint(len(s), [s[i] for i in range(len(s))] == [c for c in s])\n')
