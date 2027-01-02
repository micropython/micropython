# test construction of bytearray from different objects
# requires: bytearray

print(bytearray(b'123'))
print(bytearray('1234', 'utf-8'))
print(bytearray('12345', 'utf-8', 'strict'))
print(bytearray((1, 2)))
print(bytearray([1, 2]))

try:
    print(bytearray('1234'))
except TypeError:
    print("TypeError")

# int subclass as the length
class MyInt(int):
    pass

print(bytearray(MyInt(0)))
print(bytearray(MyInt(2)))


# __len__ that doesn't match the number of items yielded by __iter__
class Iter:
    def __init__(self, n, len):
        self.n = n
        self.len = len

    def __len__(self):
        return self.len

    def __iter__(self):
        return iter(range(self.n))


print(bytearray(Iter(64, 1)) == bytearray(range(64)))
print(bytearray(Iter(0, 100)))
b = bytearray(Iter(3, 100))
b.append(9)
print(b)
