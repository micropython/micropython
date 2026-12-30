# test handling of unicode chars in format strings

print("α".format())
print("{α}".format(α=1))

# width and precision count characters, not UTF-8 bytes
label = "T/AHT \u00b0C"
print("{label:<8.8}".format(label=label))
print("{:<9.5}".format(label))
print("{:>9.5}".format(label))
print("{:^10.6}".format(label))
print("{:.0}".format(label))
print("{:.1}".format("\u4e00\u4e8c"))
print("{:5}".format("\u4e00\u4e8c"))
print("{:>5}".format("\u03bc"))
print("{:<6.3}".format("\u03bc\u4e00\u00b0"))
print("{:{width}.{precision}}".format(label, width=9, precision=5))
