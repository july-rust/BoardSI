"""Independent J_004 slab and ABCD reference. SI inputs, decimal RI pairs."""
import json
import sys
from decimal import Decimal as D, getcontext

getcontext().prec = 80
PI = D("3.1415926535897932384626433832795028841971693993751058209749445923078164062862089986")
SIGMA = D("58e6")
MU = D("4e-7") * PI
ONE = (D(1), D(0))
LIMIT = D("1e-6")


def add(a, b):
    return a[0] + b[0], a[1] + b[1]


def sub(a, b):
    return a[0] - b[0], a[1] - b[1]


def scale(a, k):
    return a[0] * k, a[1] * k


def mul(a, b):
    return a[0]*b[0] - a[1]*b[1], a[0]*b[1] + a[1]*b[0]


def power(a):
    return a[0]**2 + a[1]**2


def div(a, b):
    return scale(mul(a, (b[0], -b[1])), 1 / power(b))


def hyperbolic(x2):
    """cosh(x), sinh(x)/x from x squared, including the DC limit."""
    if power(x2) > 1:
        c, s = hyperbolic(scale(x2, D("0.25")))
        return sub(scale(mul(c, c), 2), ONE), mul(c, s)
    # |x| <= 1. First omitted even term <= 1/80!.
    c = s = term = ONE
    for n in range(2, 80, 2):
        term = scale(mul(term, x2), D(1) / (n * (n-1)))
        c = add(c, term)
        s = add(s, scale(term, D(1) / (n+1)))
    return c, s


def slab(omega, width, thickness):
    c, s = hyperbolic((D(0), omega * MU * SIGMA * thickness**2 / 4))
    return scale(div(c, s), 1 / (width * thickness * SIGMA))


def reference(hz, dual, combined, lext, cap):
    omega = 2 * PI * hz
    signal = slab(omega, D("300e-6"), D("50e-6"))
    ret = slab(omega, D("200e-6"), D("35e-6"))
    if dual:
        upper = slab(omega, D("400e-6"), D("35e-6"))
        ret = div(mul(ret, upper), add(ret, upper))
    z = add(add(signal, ret), (D(0), omega * lext))
    y = (omega * cap * (D("0.02") if combined else 0), omega * cap)
    length, ref = D("0.001"), D(50)
    # exp([[0, Z], [Y, 0]] * length), B and C normalized to the ports.
    a, s = hyperbolic(scale(mul(z, y), length**2))
    b = scale(mul(z, s), length / ref)
    c = scale(mul(y, s), length * ref)
    den = add(scale(a, 2), add(b, c))
    det = sub(mul(a, a), mul(b, c))
    r = div(sub(b, c), den)
    return (r, div(scale(det, 2), den), div(scale(ONE, 2), den), r), (a, b, c)


def loaded_error(matrix, abcd, load):
    # Independent input impedance versus termination of the Native S matrix.
    a, b, c = abcd
    zin = div(add(mul(a, load), b), add(mul(c, load), a))
    expected = div(sub(zin, ONE), add(zin, ONE))
    gamma = div(sub(load, ONE), add(load, ONE))
    r, reverse, forward, far = matrix
    wave = div(forward, sub(ONE, mul(far, gamma)))
    actual = add(r, mul(reverse, mul(gamma, wave)))
    dissipated = 1 - power(actual) - power(wave) * (1 - power(gamma))
    if not 0 < dissipated < 1:
        raise ValueError(("loaded dissipation", load, dissipated))
    return power(sub(actual, expected)).sqrt()


def verify(data):
    name, dual, combined, lext, cap, samples = data
    if len(samples) not in (31, 32):
        raise ValueError((name, "incomplete grid"))
    worst = {}
    for hz, rows in samples:
        target, abcd = reference(D(hz), dual, combined, D(lext), D(cap))
        matrix = [tuple(map(D, pair)) for row in rows for pair in row]
        r, reverse, forward, far = matrix
        # This symmetric line is diagonal in the even and odd basis.
        if r != far or reverse != forward:
            raise ValueError((name, hz, "asymmetric matrix"))
        if not 0 < 1 - power(r) - power(forward) < 1:
            raise ValueError((name, hz, "single-port dissipation"))
        largest = max(power(add(r, forward)), power(sub(r, forward))).sqrt()
        errors = [power(sub(u, v)).sqrt() for u, v in zip(matrix, target)]
        port = ("S11", "S12", "S21", "S22")[errors.index(max(errors))]
        # Load impedance divided by 50 ohms.
        loads = [(D("0.5"), D(0)), (D(2), D(0)), (D(1), D("0.5"))]
        metrics = {
            "S": max(errors),
            "reciprocity": power(sub(reverse, forward)).sqrt(),
            "excess": max(D(0), largest - 1),
            "loaded": max(loaded_error(matrix, abcd, z) for z in loads),
        }
        for key, value in metrics.items():
            if not value.is_finite() or value > LIMIT:
                raise ValueError((name, hz, key, value, port))
            if key not in worst or value > worst[key][0]:
                worst[key] = (value, hz, port if key == "S" else "-")
    for key, (value, hz, port) in worst.items():
        text = format(value, ".12e") if value else "0"
        print(f"J004 {name} n={len(samples)} {key} {text} {hz} Hz {port}")


if __name__ == "__main__":
    verify(json.load(sys.stdin))
