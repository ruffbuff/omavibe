# Draws the two source images for the ASCII backgrounds. Original artwork,
# made here with plain Python: no photo, so no one else's license.
import math, random, sys

W, H = 1280, 720

class Canvas:
    def __init__(self, top, bottom):
        self.px = bytearray(W * H * 3)
        for y in range(H):
            t = y / (H - 1)
            row = bytes(int(top[i] + (bottom[i] - top[i]) * t) for i in range(3))
            self.px[y * W * 3:(y + 1) * W * 3] = row * W
    def blend(self, x, y, c, a):
        if 0 <= x < W and 0 <= y < H and a > 0:
            o = (y * W + x) * 3
            p = self.px
            p[o] = int(p[o] + (c[0] - p[o]) * a)
            p[o + 1] = int(p[o + 1] + (c[1] - p[o + 1]) * a)
            p[o + 2] = int(p[o + 2] + (c[2] - p[o + 2]) * a)
    def disc(self, cx, cy, r, c, a=1.0):
        for y in range(int(cy - r - 1), int(cy + r + 2)):
            for x in range(int(cx - r - 1), int(cx + r + 2)):
                d = math.hypot(x + .5 - cx, y + .5 - cy)
                edge = max(0, min(1, r - d + .5))
                if edge: self.blend(x, y, c, a * edge)
    def stroke(self, pts, width, c0, c1, a=1.0):
        # a polyline whose colour runs from c0 to c1 along its length
        n = len(pts)
        for i in range(n - 1):
            (x0, y0), (x1, y1) = pts[i], pts[i + 1]
            steps = max(1, int(math.hypot(x1 - x0, y1 - y0) / .6))
            for s in range(steps):
                t = (i + s / steps) / (n - 1)
                col = tuple(c0[k] + (c1[k] - c0[k]) * t for k in range(3))
                x, y = x0 + (x1 - x0) * s / steps, y0 + (y1 - y0) * s / steps
                w = width * (1 - .55 * t)  # blades and strokes taper to a tip
                self.disc(x, y, w / 2, col, a)
    def save(self, path):
        open(path, 'wb').write(b'P6 %d %d 255\n' % (W, H) + bytes(self.px))

def lerp(a, b, t): return tuple(a[i] + (b[i] - a[i]) * t for i in range(3))

# -- 1. Moon over a meadow ---------------------------------------------------
def moon(path):
    rnd = random.Random(7)
    cv = Canvas((9, 12, 28), (34, 42, 78))
    # stars
    for _ in range(140):
        x, y = rnd.randrange(W), rnd.randrange(int(H * .55))
        cv.disc(x, y, rnd.choice((.6, .8, 1.1)), (210, 215, 240), rnd.uniform(.25, .8))
    cx, cy, r = 640, 300, 150
    for k in range(10, 0, -1):  # halo
        cv.disc(cx, cy, r + k * 16, (120, 130, 190), .018)
    cv.disc(cx, cy, r, (238, 232, 205))
    for (dx, dy, rr) in ((-50, -30, 28), (45, 40, 22), (-20, 70, 16), (60, -55, 12), (-75, 35, 14)):
        cv.disc(cx + dx, cy + dy, rr, (214, 208, 180), .9)
    # a distant ridge
    ridge = [(x, 520 + 18 * math.sin(x / 140) + 10 * math.sin(x / 47)) for x in range(0, W + 8, 8)]
    for x, y in ridge:
        for yy in range(int(y), H):
            cv.blend(int(x), yy, (14, 20, 40), 1)
            for dx in range(1, 8): cv.blend(int(x) + dx, yy, (14, 20, 40), 1)
    # grass: many fine blades leaning with the wind
    for _ in range(26000):
        x = rnd.uniform(-20, W + 20)
        y = rnd.uniform(540, H + 20)
        h = rnd.uniform(40, 130) * (.6 + (y - 540) / 260)
        lean = -.35 + .5 * math.sin(x / 160) + rnd.uniform(-.2, .2)
        pts = []
        for s in range(7):
            t = s / 6
            ang = -math.pi / 2 + lean * t * t * 1.6
            pts.append((x + math.cos(ang) * h * t + math.sin(x / 40) * 3 * t, y + math.sin(ang) * h * t))
        base = lerp((14, 46, 52), (30, 88, 84), rnd.random())
        tip = lerp((90, 168, 140), (190, 214, 170), rnd.random())
        cv.stroke(pts, rnd.uniform(1.6, 2.6), base, tip, rnd.uniform(.6, 1))
    cv.save(path)

# -- 2. A vortex of fine strokes -----------------------------------------------
def vortex(path):
    rnd = random.Random(11)
    cv = Canvas((10, 11, 24), (14, 16, 36))
    cx, cy = 640, 360
    palette = [(46, 64, 140), (96, 100, 200), (170, 120, 210), (240, 160, 170), (252, 214, 150)]
    def colour(r):
        t = max(0, min(.999, 1 - r / 420)) * (len(palette) - 1)
        i = int(t); return lerp(palette[i], palette[i + 1], t - i)
    for _ in range(42000):
        ang = rnd.uniform(0, 2 * math.pi)
        r = 30 + 380 * rnd.random() ** .8
        x, y = cx + math.cos(ang) * r * 1.35, cy + math.sin(ang) * r * .78
        pts = [(x, y)]
        for _ in range(8):
            dx, dy = x - cx, (y - cy) * 1.35 / .78
            rr = math.hypot(dx, dy) + 1e-6
            # tangential flow with a gentle inward spiral and some noise
            tx, ty = -dy / rr, dx / rr
            ix, iy = -dx / rr, -dy / rr
            wob = math.sin(rr / 37 + math.atan2(dy, dx) * 3) * .35
            vx, vy = tx + ix * (.22 + wob * .3), ty + iy * (.22 + wob * .3)
            step = 5 + rnd.random() * 2
            x += vx * step; y += vy * step * .78 / 1.35
            pts.append((x, y))
        rr0 = math.hypot((pts[0][0] - cx) / 1.35, (pts[0][1] - cy) / .78)
        c = colour(rr0)
        cv.stroke(pts, rnd.uniform(1.4, 2.4), tuple(v * .75 for v in c), c, rnd.uniform(.55, .95))
    for k in range(14, 0, -1):
        cv.disc(cx, cy, 18 + k * 7, (255, 230, 190), .05)
    cv.disc(cx, cy, 20, (255, 244, 220))
    cv.save(path)

moon('moon.ppm'); vortex('vortex.ppm')
