# Test sin(), cos() and tan() of angles that must first be brought into range

try:
    from math import sin, cos, tan
except ImportError:
    print("SKIP")
    raise SystemExit

# These need at most 20 significant bits, so that every size of float holds them exactly.
angles = (
    (1, 1),
    (2, 1),
    (3, 1),
    (4, 1),
    (5, 1),
    (6, 1),
    (7, 1),
    (100, 1),
    (1000, 1),
    (1000001, 1),
    # Next to pi/2, pi and 100 turns.
    (411775, 262144),
    (411775, 131072),
    (643398, 1024),
    # Next to larger multiples of pi/2, where a small error in the reduction shows.
    (727241, 128),
    (721561, 16),
    (102573, 2),
)

for numerator, denominator in angles:
    for sign in (1, -1):
        x = sign * numerator / denominator
        print("{} / {}:".format(sign * numerator, denominator), end="")
        for function in (sin, cos, tan):
            print(" {:.5g}".format(function(x)), end="")
        print()

# A large angle, 667313 * 2**20. It is about 0.001 below a multiple of 2 * pi. Far larger angles
# are left out, because mingw-w64's sin() and cos() are wrong there.
x = 667313 * 1048576.0
print("{:.5g} {:.5g} {:.5g}".format(sin(x), cos(x), tan(x)))
