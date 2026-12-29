"""Generate i004.csv on stdout with mpmath. SI inputs, row-major complex RI."""
import mpmath as m

m.mp.dps = 80
print("Hz,R,L,G,C,length,Zref,S11r,S11i,S12r,S12i,S21r,S21i,S22r,S22i")
for row in (
    "0 20 250e-9 0 100e-12 0.1 50",
    "1 20 250e-9 0 100e-12 0.1 50",
    "1e6 0 320e-9 0.00001 90e-12 0.1 50",
    "1e8 0 300e-9 0 105e-12 0.1 50",
    "1e9 10 250e-9 0.004 100e-12 0.1 50",
    "2e9 15 270e-9 0.007 103e-12 0.1 50",
    "30e9 31 290e-9 0.12 110e-12 0.1 50",
    "30e9 31 290e-9 0.12 110e-12 0.037 73",
):
    f, r, l, g, c, length, ref = map(m.mpf, row.split())
    jw = 2j * m.pi * f
    z, y = r + jw*l, g + jw*c
    if f:
        gamma = m.sqrt(z*y)
        zc = z/gamma
        a = d = m.cosh(gamma*length)
        b = zc*m.sinh(gamma*length)
        h = m.sinh(gamma*length)/zc
    else:
        a = d = 1
        b, h = r*length, 0
    den = a + b/ref + h*ref + d
    s = ((a+b/ref-h*ref-d)/den, 2*(a*d-b*h)/den,
         2/den, (-a+b/ref-h*ref+d)/den)
    print(row.replace(" ", ","), *(m.nstr(v, 30) for x in s
          for v in (m.re(x), m.im(x))), sep=",")
