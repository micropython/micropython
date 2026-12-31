# bytes.format must keep byte-based width and precision for UTF-8 data

data = b"\xc2\xb0C"
print(b"{:<4s}".format(data))
print(b"{:>4s}".format(data))
print(b"{:.2s}".format(data))
print(b"{:>4.2s}".format(data))
