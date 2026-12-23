"""
categories: Types,memoryview
description: memoryview can become detached from its target if the target is resized
cause: CPython prevents a ``bytearray`` or ``io.bytesIO`` object from changing size while there is a ``memoryview`` object that references it. MicroPython requires the programmer to manually ensure that an object is not resized while any ``memoryview`` references it.

If resizing a ``bytearray`` or ``array.array`` moves its data then any existing memoryview(s) keep referencing the old data, and no longer reflect changes to the object.
workaround: Do not change the size of any ``bytearray`` or ``io.bytesIO`` object that has a ``memoryview`` assigned to it.
"""

b = bytearray(b"abcdefg")
m = memoryview(b)
b.extend(b"hijklmnop")
print(b, bytes(m))
