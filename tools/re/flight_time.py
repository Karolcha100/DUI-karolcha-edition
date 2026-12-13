"""WarGame3 131544 artillery flight time, transcribed from 0xF23A80 (speed escalation) and 0xF26D90 (launch-angle Newton). See shell-flight-notes.md."""
import math
G = -3000.0
def solve(v, k, d, dz):
    theta = 0.0 if dz >= 0 or d == 0 else math.atan2(dz, d)
    best = 3.4e38; it = 0
    while True:
        it += 1
        c, s = math.cos(theta), math.sin(theta)
        vx, vz = c*v, s*v
        if vx - d*k < 1e-4: return None
        T = max(0.0, -math.log((vx - d*k)/vx)/k)
        e = math.exp(-k*T)
        X = vx*(1-e)/k
        V = math.hypot(vx, vz); cn, sn = vx/V, vz/V
        deriv = X*(V*V*cn + G*X*sn - V*k*X) / ((vx - X*k) * cn*cn*V)
        Z = (vz - G/k)*(1-e)/k + (G/k)*T
        if deriv <= 0: return None
        err = dz - Z
        tn = theta + err/deriv
        if tn > 1.5676548: tn = theta + 0.9*(1.5676548 - theta)
        best = min(best, abs(theta - tn)); theta = tn
        if err < 1.5 and it > 15: return vx, vz, it
        if best <= 0.0005: return vx, vz, it
def flight(v, k, d, dz=0.0, anim=0.0):
    if d < 0.001: return 1e-4 + anim, v
    v0 = v
    while v*v <= 3.0625e38:
        r = solve(v, k, d, dz)
        if r:
            vx = r[0]
            x = vx - d*k
            T = 0.2 if x < 1e-4 else max(0.0, -math.log(x/vx)/k)
            return T + anim, v
        v *= 1.2
    return math.hypot(d, dz)/75000 + anim, v
if __name__ == '__main__':
    N = 74.2857  # native per displayed metre (26 / 0.35)
    for v, k in ((55000, .01), (43000, .01), (36000, .01), (55000, .001)):
        row = []
        for km in (2, 4, 6, 8, 10, 12, 15, 18, 22, 26, 30):
            t, vu = flight(v, k, km*1000*N)
            row.append(f"{km}km {t:5.1f}s{'*' if vu > v else ' '}")
        print(f"v={v} k={k}:", ' '.join(row))
