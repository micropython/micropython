gen = (i for i in range(10))
for i in gen:
    print(i)

print(list(i for i in range(2)))
print(list((i for i in ()),))
print(list(zip((i for i in range(2)), (2, 3))))
print(list(zip((2, 3), (i for i in range(2)))))
