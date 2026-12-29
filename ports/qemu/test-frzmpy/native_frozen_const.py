# Test freezing native and viper code that loads 32-bit constants.
# The functions have different sizes so that they get different alignments.

import micropython


@micropython.viper
def viper_const1() -> int:
    return 0x12345678


@micropython.viper
def viper_const2(a: int) -> int:
    return 0x12345678


@micropython.viper
def viper_const3(a: int, b: int) -> int:
    a += b
    return 0x12345678


@micropython.viper
def viper_const4(a: int, b: int) -> int:
    a += b
    b += a
    a += 1
    return 0x12345678


@micropython.native
def native_const1():
    return 0x12345678


@micropython.native
def native_const2(a):
    return 0x12345678


@micropython.native
def native_const3(a, b):
    a += b
    b += a
    return 0x12345678


@micropython.native
def native_const4(a, b):
    a += b
    return 0x12345678
