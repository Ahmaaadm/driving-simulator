#!/usr/bin/env python3
"""Designs the Highland route (game/scenes/highlands.tscn) like a road engineer's alignment:
a closed polygon of waypoints whose corners are rounded with circular arcs of a chosen radius,
heights given at some waypoints (the rest follow by distance), smoothed into vertical curves.
The loop runs through a village of narrow streets, out along a country road, onto a small
2+2 highway, up a switchback mountainside to a pass and down a twisting descent.

    python3 tools/make_highland_route.py [preview.png]

Prints the Curve3D point data, the road zones and the mountain peaks for the scene, and with
a file name draws the plan and the elevation profile.
"""
import math
import sys

STEP = 2.5  # m between alignment points
SMOOTH = 80.0  # m: vertical curves (moving average of the height profile)

# Waypoints in metres, east and north (the scene's X is -east, Z is north):
# (east, north, corner radius, height or None, zone starting after this corner or None).
WAYPOINTS = [
    # Village: narrow streets with right-angle corners between the houses.
    (0, -40, 0, 0.0, "village"),       # start, heading north up the main street
    (0, 110, 11, 0.5, None),
    (-90, 110, 11, None, None),
    (-90, 215, 12, 3.0, None),
    (60, 215, 11, None, None),
    (60, 300, 14, 6.0, None),
    (170, 300, 40, 6.0, "country"),
    # Country road out to the highway.
    (330, 520, 160, None, None),
    (420, 860, 220, 10.0, None),
    (700, 1000, 260, 12.0, "highway"),
    # The highway: long sweeping curves, gentle grades.
    (1500, 1080, 900, 20.0, None),
    (2300, 1350, 800, None, None),
    (2750, 1900, 700, 34.0, None),
    (2900, 2400, 300, 38.0, "mountain"),
    # Mountain: switchbacks up the hillside.
    (3100, 2560, 60, 46.0, None),
    (2780, 2640, 13, None, None),     # hairpin
    (3120, 2710, 13, None, None),     # hairpin
    (2760, 2780, 13, None, None),     # hairpin
    (3140, 2850, 13, None, None),     # hairpin
    (2780, 2920, 14, None, None),     # hairpin
    (3080, 2990, 30, None, None),
    (3000, 3120, 45, None, None),
    (2700, 3200, 80, 230.0, None),    # the pass
    # The descent: tight bends winding down the other side.
    (2450, 3150, 30, None, None),
    (2400, 2980, 28, None, None),
    (2200, 3020, 32, None, None),
    (2120, 2860, 30, None, None),
    (1950, 2900, 35, None, None),
    (1860, 2700, 40, 120.0, None),
    (1600, 2680, 70, 90.0, "country"),
    # Country road back down to the village.
    (1100, 2300, 300, 60.0, None),
    (400, 1800, 250, 35.0, None),
    (-150, 1300, 220, 20.0, None),
    (-350, 700, 180, 10.0, None),
    (-250, 300, 60, 4.0, "village"),
    (0, -260, 25, 0.0, None),
    (60, -200, 12, None, None),
    (0, -150, 12, None, None),
]

PEAK_TOP = 70.0  # m the summit rises above the pass


def fillet():
    n = len(WAYPOINTS)
    pts = [(w[0], w[1]) for w in WAYPOINTS]
    corners = []
    for i in range(n):
        p0, p1, p2 = pts[i - 1], pts[i], pts[(i + 1) % n]
        a = (p1[0] - p0[0], p1[1] - p0[1])
        b = (p2[0] - p1[0], p2[1] - p1[1])
        la, lb = math.hypot(*a), math.hypot(*b)
        a, b = (a[0] / la, a[1] / la), (b[0] / lb, b[1] / lb)
        turn = math.atan2(a[0] * b[1] - a[1] * b[0], a[0] * b[0] + a[1] * b[1])
        r = WAYPOINTS[i][2]
        t = r * math.tan(abs(turn) / 2) if r > 0 else 0.0
        corners.append((p1, a, b, turn, r, t, la, lb))
    # Check the tangents fit on each leg.
    for i in range(n):
        need = corners[i][5] + corners[(i + 1) % n][5]
        leg = corners[i][7]
        if need > leg:
            print("WARNING: corners %d and %d overlap (%.0f m of tangent on a %.0f m leg)" % (i, (i + 1) % n, need, leg))
    # Walk: from each corner's arc end to the next corner's arc start, then the arc.
    path = []  # (east, north, waypoint index of the last corner)
    def add(e, nn, idx):
        if path:
            pe, pn, _ = path[-1]
            d = math.hypot(e - pe, nn - pn)
            if d < 1e-6:
                return
        path.append((e, nn, idx))
    for i in range(n):
        p1, a, b, turn, r, t, la, lb = corners[i]
        start = (p1[0] - a[0] * t, p1[1] - a[1] * t)
        end = (p1[0] + b[0] * t, p1[1] + b[1] * t)
        # Straight from the previous arc end to this arc start.
        if path:
            pe, pn, _ = path[-1]
            d = math.hypot(start[0] - pe, start[1] - pn)
            k = max(1, int(d / STEP))
            for j in range(1, k + 1):
                add(pe + (start[0] - pe) * j / k, pn + (start[1] - pn) * j / k, (i - 1) % n)
        else:
            add(start[0], start[1], (i - 1) % n)
        if r > 0 and abs(turn) > 1e-4:
            # Arc centre: to the inside of the turn.
            side = 1 if turn > 0 else -1
            normal = (-a[1] * side, a[0] * side)
            c = (start[0] + normal[0] * r, start[1] + normal[1] * r)
            ang0 = math.atan2(start[1] - c[1], start[0] - c[0])
            k = max(2, int(abs(turn) * r / STEP))
            for j in range(1, k + 1):
                ang = ang0 + turn * j / k
                add(c[0] + math.cos(ang) * r, c[1] + math.sin(ang) * r, i if j > k / 2 else (i - 1) % n)
        else:
            add(end[0], end[1], i)
    # Close: straight back to the first point.
    pe, pn, _ = path[-1]
    fe, fn, _ = path[0]
    d = math.hypot(fe - pe, fn - pn)
    k = max(1, int(d / STEP))
    for j in range(1, k):
        add(pe + (fe - pe) * j / k, pn + (fn - pn) * j / k, n - 1)
    return path


def profile(path):
    dist = [0.0]
    for i in range(1, len(path)):
        dist.append(dist[-1] + math.hypot(path[i][0] - path[i - 1][0], path[i][1] - path[i - 1][1]))
    total = dist[-1] + math.hypot(path[0][0] - path[-1][0], path[0][1] - path[-1][1])
    # Height anchors: at the point nearest each waypoint that gives a height.
    anchors = []
    for wi, w in enumerate(WAYPOINTS):
        if w[3] is None:
            continue
        best = min(range(len(path)), key=lambda j: (path[j][0] - w[0]) ** 2 + (path[j][1] - w[1]) ** 2)
        anchors.append((dist[best], w[3]))
    anchors.sort()
    def raw(d):
        d %= total
        pts = anchors + [(anchors[0][0] + total, anchors[0][1])]
        prev = (anchors[-1][0] - total, anchors[-1][1])
        for a in pts:
            if d <= a[0]:
                return prev[1] + (a[1] - prev[1]) * (d - prev[0]) / max(a[0] - prev[0], 1e-6)
            prev = a
        return anchors[0][1]
    heights = []
    half = int(SMOOTH / 2 / STEP)
    rawh = [raw(d) for d in dist]
    n = len(path)
    for i in range(n):
        s = 0.0
        for k in range(-half, half + 1):
            s += rawh[(i + k) % n]
        heights.append(s / (2 * half + 1))
    return dist, heights, total


def zones_of(path, dist):
    zones = []
    current = None
    for i, p in enumerate(path):
        z = WAYPOINTS[p[2]][4]
        # A waypoint's zone starts once its corner is behind us.
        if z is not None and z != current and p[2] != getattr(zones_of, "_last", None):
            pass
    # Simpler: zone at each point = zone of the latest waypoint (by index) passed that sets one.
    marks = {}
    for wi, w in enumerate(WAYPOINTS):
        if w[4] is not None:
            marks[wi] = w[4]
    last = None
    for i, p in enumerate(path):
        wi = p[2]
        # The zone in force: the nearest waypoint at or before wi that sets one.
        k = wi
        while k not in marks:
            k = (k - 1) % len(WAYPOINTS)
        if marks[k] != last:
            zones.append((dist[i], marks[k]))
            last = marks[k]
    return zones


# Side roads branching off the loop (east, north, corner radius, height or None). Each starts at
# the loop's edge, square to it, at the loop's height; `end_on` joins the loop again (a
# connector), otherwise the road ends (in a village square).
BRANCHES = [
    {
        "name": "HighVillageRoad", "village_after": 800.0,
        "start_near": (2700, 3200), "toward": (2700, 3300),
        "points": [(2860, 3300, 22, None), (2800, 3460, 13, None), (2620, 3500, 14, None), (2460, 3420, 13, None),
                   (2420, 3580, 15, None), (2560, 3680, 20, None), (2700, 3640, 0, 318.0)],
    },
    {
        "name": "ForestRoad", "village_after": None,
        "start_near": (1650, 1100), "toward": (1650, 1300),
        "points": [(1700, 1300, 100, None), (1500, 1550, 80, None), (1560, 1800, 70, None), (1350, 2000, 90, None),
                   (1150, 2100, 60, None)],
        "end_on": (950, 2190),
    },
]
PAVED_HALF = {"country": 4.5, "highway": 9.5, "village": 4.8, "mountain": 3.5}


def open_path(points):
    """Fillet an open polyline: (east, north, radius, height) with fixed ends."""
    out = [(points[0][0], points[0][1])]
    for i in range(1, len(points) - 1):
        p0, p1, p2 = points[i - 1], points[i], points[i + 1]
        a = (p1[0] - p0[0], p1[1] - p0[1]); b = (p2[0] - p1[0], p2[1] - p1[1])
        la, lb = math.hypot(*a), math.hypot(*b)
        a = (a[0] / la, a[1] / la); b = (b[0] / lb, b[1] / lb)
        turn = math.atan2(a[0] * b[1] - a[1] * b[0], a[0] * b[0] + a[1] * b[1])
        r = points[i][2]
        t = min(r * math.tan(abs(turn) / 2), la * 0.48, lb * 0.48) if r > 0 else 0.0
        r = t / math.tan(abs(turn) / 2) if abs(turn) > 1e-4 and r > 0 else 0.0
        start = (p1[0] - a[0] * t, p1[1] - a[1] * t)
        pe, pn = out[-1]
        d = math.hypot(start[0] - pe, start[1] - pn); k = max(1, int(d / STEP))
        for j in range(1, k + 1):
            out.append((pe + (start[0] - pe) * j / k, pn + (start[1] - pn) * j / k))
        if r > 0:
            side = 1 if turn > 0 else -1
            normal = (-a[1] * side, a[0] * side)
            c = (start[0] + normal[0] * r, start[1] + normal[1] * r)
            ang0 = math.atan2(start[1] - c[1], start[0] - c[0])
            k = max(2, int(abs(turn) * r / STEP))
            for j in range(1, k + 1):
                ang = ang0 + turn * j / k
                out.append((c[0] + math.cos(ang) * r, c[1] + math.sin(ang) * r))
    pe, pn = out[-1]; end = points[-1]
    d = math.hypot(end[0] - pe, end[1] - pn); k = max(1, int(d / STEP))
    for j in range(1, k + 1):
        out.append((pe + (end[0] - pe) * j / k, pn + (end[1] - pn) * j / k))
    return out


def branches(path, dist, heights, zones, total):
    def zone_at(d):
        kind = zones[0][1]
        for start, k in zones:
            if d >= start:
                kind = k
        return kind
    def nearest(e, n):
        return min(range(len(path)), key=lambda j: (path[j][0] - e) ** 2 + (path[j][1] - n) ** 2)
    def frame(i):
        a, b = path[i - 2], path[(i + 2) % len(path)]
        f = (b[0] - a[0], b[1] - a[1]); l = math.hypot(*f)
        f = (f[0] / l, f[1] / l)
        return f, (f[1], -f[0])  # forward, one side (east-north)
    def attach(i, toward):
        f, side = frame(i)
        if (toward[0] - path[i][0]) * side[0] + (toward[1] - path[i][1]) * side[1] < 0:
            side = (-side[0], -side[1])
        half = PAVED_HALF[zone_at(dist[i])] - 0.4
        mouth = (path[i][0] + side[0] * half, path[i][1] + side[1] * half)
        stub = (mouth[0] + side[0] * 25.0, mouth[1] + side[1] * 25.0)
        return mouth, stub
    results = []
    clear = []
    for br in BRANCHES:
        i0 = nearest(*br["start_near"])
        mouth, stub = attach(i0, br["toward"])
        pts = [(mouth[0], mouth[1], 0, heights[i0] + 0.015), (stub[0], stub[1], 0, None)] + list(br["points"])
        clear.append((dist[i0], 16.0))
        if "end_on" in br:
            i1 = nearest(*br["end_on"])
            mouth1, stub1 = attach(i1, br["points"][-1][:2])
            pts += [(stub1[0], stub1[1], 0, None), (mouth1[0], mouth1[1], 0, heights[i1] + 0.015)]
            clear.append((dist[i1], 16.0))
        line = open_path(pts)
        d = [0.0]
        for j in range(1, len(line)):
            d.append(d[-1] + math.hypot(line[j][0] - line[j - 1][0], line[j][1] - line[j - 1][1]))
        # Heights: anchors at the given points, linear between, smoothed (but the ends held).
        anchors = []
        for p in pts:
            if p[3] is None:
                continue
            j = min(range(len(line)), key=lambda q: (line[q][0] - p[0]) ** 2 + (line[q][1] - p[1]) ** 2)
            anchors.append((d[j], p[3]))
        anchors.sort()
        def raw(x):
            if x <= anchors[0][0]:
                return anchors[0][1]
            for a, b in zip(anchors, anchors[1:]):
                if x <= b[0]:
                    return a[1] + (b[1] - a[1]) * (x - a[0]) / max(b[0] - a[0], 1e-6)
            return anchors[-1][1]
        rh = [raw(x) for x in d]
        half = int(SMOOTH / 2 / STEP)
        h = []
        for j in range(len(line)):
            lo, hi = max(0, j - half), min(len(line) - 1, j + half)
            h.append(sum(rh[lo:hi + 1]) / (hi - lo + 1))
        # The junction ends stay exactly on the loop's surface.
        for j in range(len(line)):
            w = min(1.0, d[j] / 30.0)
            h[j] = rh[j] + (h[j] - rh[j]) * w
            if "end_on" in br:
                w2 = min(1.0, (d[-1] - d[j]) / 30.0)
                h[j] = rh[j] + (h[j] - rh[j]) * w2
        steep = max(abs(h[j] - h[j - 1]) / max(d[j] - d[j - 1], 1e-6) * 100 for j in range(1, len(line)))
        zones_b = ["0:mountain" if br["name"] == "HighVillageRoad" else "0:country"]
        if br.get("village_after"):
            zones_b.append("%.1f:village" % br["village_after"])
        pts3 = [(-line[j][0], h[j], line[j][1]) for j in range(0, len(line), 4)]
        if (len(line) - 1) % 4:
            pts3.append((-line[-1][0], h[-1], line[-1][1]))
        data = []
        for j in range(len(pts3)):
            a = pts3[max(0, j - 1)]; b = pts3[min(len(pts3) - 1, j + 1)]
            t = [(b[k] - a[k]) / (6.0 if 0 < j < len(pts3) - 1 else 3.0) for k in range(3)]
            p = pts3[j]
            data += [-t[0], -t[1], -t[2], t[0], t[1], t[2], p[0], p[1], p[2]]
        results.append((br["name"], d[-1], h, steep, zones_b, len(pts3), data, line))
        print("BRANCH %s length %.0f m, %.0f -> %.0f m, steepest %.1f %%" % (br["name"], d[-1], h[0], h[-1], steep))
    return results, clear


def main():
    path = fillet()
    dist, heights, total = profile(path)
    zones = zones_of(path, dist)
    grades = []
    for i in range(1, len(path)):
        dd = dist[i] - dist[i - 1]
        grades.append(abs(heights[i] - heights[i - 1]) / max(dd, 1e-6) * 100)
    print("length %.0f m, highest %.0f m, steepest %.1f %%" % (total, max(heights), max(grades)))
    # Scene coordinates: X = -east, Z = north, centred on the map.
    xs = [-p[0] for p in path]
    zs = [p[1] for p in path]
    print("bounds x %.0f..%.0f z %.0f..%.0f" % (min(xs), max(xs), min(zs), max(zs)))
    print("CENTRE %.1f %.1f" % ((min(xs) + max(xs)) / 2, (min(zs) + max(zs)) / 2))
    pts = [(xs[i], heights[i], zs[i]) for i in range(0, len(path), 4)]  # a curve point every 10 m
    n = len(pts)
    data = []
    for i in range(n):
        p, a, b = pts[i], pts[i - 1], pts[(i + 1) % n]
        t = [(b[k] - a[k]) / 6.0 for k in range(3)]
        data += [-t[0], -t[1], -t[2], t[0], t[1], t[2], p[0], p[1], p[2]]
    print("POINT_COUNT", n)
    print("POINTS", ", ".join("%.3f" % v for v in data))
    print("ZONES", " ".join("%.1f:%s" % z for z in zones))
    # The massif: the summit above the pass and broad shoulders under the switchbacks.
    mountain = [i for i in range(len(path)) if any(zs_ <= dist[i] for zs_, k in zones if k == "mountain")]
    top = max(range(len(path)), key=lambda i: heights[i])
    sw = [i for i in range(len(path)) if heights[i] > 60.0]
    cx = sum(xs[i] for i in sw) / len(sw)
    cz = sum(zs[i] for i in sw) / len(sw)
    peaks = [(xs[top] + 60.0, zs[top] + 180.0, heights[top] + PEAK_TOP, 330.0), (cx, cz, heights[top] * 0.62, 620.0)]
    print("PEAKS", " ".join("%.1f,%.1f,%.1f,%.1f" % p for p in peaks))
    side_roads, clear = branches(path, dist, heights, zones, total)
    for name, length, h, steep, zones_b, count, data, line in side_roads:
        print("ROAD", name, count, " ".join(zones_b))
        print("ROADPOINTS", name, ", ".join("%.3f" % v for v in data))
    print("CLEAR", " ".join("%.1f:%.1f" % c for c in clear))
    if len(sys.argv) > 1:
        import matplotlib
        matplotlib.use("Agg")
        import matplotlib.pyplot as plt
        colors = {"village": "tab:red", "country": "tab:green", "highway": "tab:blue", "mountain": "tab:brown"}
        def zone_at(d):
            kind = zones[0][1]
            for start, k in zones:
                if d >= start:
                    kind = k
            return kind
        fig, (a, b) = plt.subplots(1, 2, figsize=(18, 8))
        for i in range(len(path) - 1):
            c = colors[zone_at(dist[i])]
            a.plot([path[i][0], path[i + 1][0]], [path[i][1], path[i + 1][1]], color=c, lw=1.5)
            b.plot([dist[i], dist[i + 1]], [heights[i], heights[i + 1]], color=c, lw=2)
        for px, pz, h, r in peaks:
            a.add_patch(plt.Circle((-px, pz), r, fill=False, ls="--", color="gray"))
        for name, length, h, steep, zones_b, count, data, line in side_roads:
            a.plot([p[0] for p in line], [p[1] for p in line], color="tab:purple", lw=1.5)
        a.plot([path[0][0]], [path[0][1]], "ko")
        a.set_aspect("equal")
        a.set_title("plan (east right, north up; start = dot)")
        b.set_title("elevation (steepest %.1f %%)" % max(grades))
        b.set_xlabel("m along the road")
        fig.savefig(sys.argv[1], dpi=70)


if __name__ == "__main__":
    main()
