# requires: native viper

import native_frozen_const as c

print(hex(c.viper_const1()))
print(hex(c.viper_const2(1)))
print(hex(c.viper_const3(1, 2)))
print(hex(c.viper_const4(1, 2)))
print(hex(c.native_const1()))
print(hex(c.native_const2(1)))
print(hex(c.native_const3(1, 2)))
print(hex(c.native_const4(1, 2)))
