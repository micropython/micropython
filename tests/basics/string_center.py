try:
    str.center
except:
    print("SKIP")
    raise SystemExit

print("foo".center(0))
print("foo".center(1))
print("foo".center(3))
print("foo".center(4))
print("foo".center(5))
print("foo".center(6))
print("foo".center(20))

# negative width
print(repr("a".center(-1)))
print(repr("abc".center(-100)))
