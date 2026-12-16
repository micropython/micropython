# Test __build_class__ when the class body returns something that's not a cell.
C = __build_class__(lambda: 1, "C")
print(isinstance(C, type))
