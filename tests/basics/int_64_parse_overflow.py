# requires: int-64 !int-big

for value, base in (
    ("18446744073709551616", 10),
    ("-18446744073709551617", 10),
    ("3w5e11264sgsg", 36),
):
    try:
        print(int(value, base))
    except OverflowError:
        print("OverflowError")
