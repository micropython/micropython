# test round() with integral values

tests = [
    False, True,
    0, 1, -1, 10
]
for t in tests:
    print(round(t))

# round(x, None) is equivalent to round(x)
print(round(0, None))
print(round(1, None))
print(round(-1, None))
