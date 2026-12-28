"""H_004 independent lossless ABCD reference, SI inputs, row-major S."""
import json
import sys
from decimal import Decimal as D, getcontext

getcontext().prec = 70
PI = D("3.141592653589793238462643383279502884197169399375105820974944592307816")
LIMIT = D("1e-6")


def reference(l, c, length, zref, hz):
    theta = 2 * PI * hz * length * (l * c).sqrt()
    if not 0 <= theta <= PI:
        raise ValueError("outside qualified Taylor interval")
    # At pi the first omitted term is bounded by pi**100 / 100!.
    sine, cosine = theta, D(1)
    odd, even = sine, cosine
    for n in range(2, 100, 2):
        even *= -theta * theta / ((n - 1) * n)
        odd *= -theta * theta / (n * (n + 1))
        sine += odd
        cosine += even
    z0 = (l / c).sqrt()
    b, g = z0 * sine / zref, sine * zref / z0
    x, y = 2 * cosine, b + g
    norm = x*x + y*y
    r = ((b-g)*y/norm, (b-g)*x/norm)
    t = (2*x/norm, -2*y/norm)
    return [r, t, t, r]


def distance(a, b):
    return ((a[0]-b[0])**2 + (a[1]-b[1])**2).sqrt()


def residuals(s):
    a, b, c, d = s
    u = sum(x*x for pair in (a, c) for x in pair)
    v = sum(x*x for pair in (b, d) for x in pair)
    real = sum(x*z + y*w for (x, y), (z, w) in ((a, b), (c, d)))
    imag = sum(x*w - y*z for (x, y), (z, w) in ((a, b), (c, d)))
    cross = (real**2 + imag**2).sqrt()
    largest = (u + v + ((u-v)**2 + 4*cross**2).sqrt()) / 2
    return (distance(b, c), max(D(0), largest.sqrt()-1),
            max(abs(u-1), abs(v-1), cross))


def verify(data):
    name, line, points = data
    print("H004 input", name, line)
    params = [D.from_float(float(x)) for x in line]
    if len(points) != (32 if name == "PH07-bottom" else 31):
        raise ValueError("missing sweep samples")
    worst = {}
    for hz, matrix in points:
        ref = reference(*params, D.from_float(float(hz)))
        if len(matrix) != 4 or any(len(p) != 2 for p in matrix):
            raise ValueError("incomplete matrix")
        s = [tuple(D.from_float(float(x)) for x in pair) for pair in matrix]
        errors = [distance(x, y) for x, y in zip(s, ref)]
        port = ("S11", "S12", "S21", "S22")[errors.index(max(errors))]
        print("H004 RI", name, hz, [[format(x, ".24e") for x in pair] for pair in ref])
        for key, value in zip(("error", "reciprocity", "passivity", "unitarity"),
                              (max(errors), *residuals(s))):
            if not value.is_finite() or value > LIMIT:
                raise ValueError((name, hz, port, key, value))
            if key not in worst or value > worst[key][0]:
                worst[key] = (value, hz, port if key == "error" else "-")
    for key, (value, hz, port) in worst.items():
        print(f"H004 MAX {name} {key} {value:.12e} {hz} Hz {port}")


if __name__ == "__main__":
    verify(json.load(sys.stdin))
