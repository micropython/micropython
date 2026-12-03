"""
categories: Core,Classes
description: A class created by a metaclass is an instance of ``type``, not of the metaclass, and subclasses don't inherit the metaclass.
cause: MicroPython classes don't record the metaclass that created them, so ``type(cls)`` is always ``type`` and a subclass without ``metaclass=`` is created by ``type``.
workaround: Give ``metaclass=`` explicitly on each subclass that needs it.
"""


class Meta(type):
    def __new__(meta, name, bases, dct):
        print("Meta.__new__", name)
        if hasattr(type, "__new__"):
            return type.__new__(meta, name, bases, dct)
        return type(name, bases, dct)


class A(metaclass=Meta):
    pass


class B(A):
    pass


print(type(A) is Meta, isinstance(B, Meta))
