"""
categories: Core,Classes
description: A metaclass ``__init__`` is called even when its ``__new__`` returns a class created by ``type()``.
cause: MicroPython's ``type`` has no ``__new__``, so a metaclass ``__new__`` must create the class by calling ``type(name, bases, dct)``. That class is not an instance of the metaclass, but MicroPython still calls the metaclass ``__init__`` on it, as CPython does for a class created by ``type.__new__(meta, name, bases, dct)``.
workaround: For code that runs on both, create the class with ``type.__new__(meta, name, bases, dct)`` when ``hasattr(type, "__new__")`` and with ``type(name, bases, dct)`` otherwise.
"""


class Meta(type):
    def __new__(meta, name, bases, dct):
        return type(name, bases, dct)

    def __init__(cls, name, bases, dct):
        print("Meta.__init__", name)


class A(metaclass=Meta):
    pass
