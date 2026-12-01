# Yeoul's flower garden in the sleeping city (ContentDesign.md 6.7): a small plot against the back wall of an old
# two-storey house, where her parents lie asleep among the flowers she keeps. Raised beds of cream, yellow and
# pink flowers on three sides, a low picket fence with its gate open toward the camera (-Y), a bench with a
# watering can, a trellis arch of leaves and flowers over the gate. The middle is left open for the two who sleep
# there (placed by the game), and the seed jar on the bench.
import math

from gse import geo, mat, pipeline

GW = 6.0       # the plot, across
GD = 4.6       # and deep


def build():
	wall = mat.make("garden_wall", (0.66, 0.62, 0.56), pattern="plaster", rough=0.9, bump=0.3, grime=0.6, edge=0.25)
	trim = mat.make("garden_trim", (0.46, 0.44, 0.40), pattern="concrete", rough=0.9, bump=0.35)
	board = mat.make("garden_board", (0.45, 0.36, 0.26), pattern="planks", rough=0.88, bump=0.4)
	dark = mat.make("garden_dark", (0.07, 0.07, 0.065), rough=0.95, grime=0.0, edge=0.0, bump=0.0)
	can_m = mat.make("garden_can", (0.30, 0.48, 0.42), pattern="rust", rough=0.6, bump=0.2, amount=0.35)
	soil = mat.get("soil")
	wood = mat.get("wood")
	wood_grey = mat.get("wood_grey")
	leaf = mat.get("leaf")
	leaf_dark = mat.get("leaf_dark")
	moss = mat.get("moss")
	glow = mat.get("spore_glow")
	cream = mat.make("garden_cream", (0.88, 0.84, 0.66), rough=0.8, bump=0.2, grime=0.1, edge=0.05)
	yellow = mat.make("garden_yellow", (0.86, 0.68, 0.22), rough=0.8, bump=0.2, grime=0.1, edge=0.05)
	pink = mat.make("garden_pink", (0.80, 0.52, 0.55), rough=0.8, bump=0.2, grime=0.1, edge=0.05)
	rnd = geo.rng(97)

	parts = []
	hard = []

	# The back of the house behind it: two storeys of wall, a boarded window, a downpipe.
	back = GD * 0.5 + 0.4
	hard.append(geo.box((GW + 2.0, 0.6, 6.2), (0, back, 3.1), mat=wall, bevel=0.04, name="house_wall"))
	hard.append(geo.box((GW + 2.2, 0.8, 0.25), (0, back, 6.3), mat=trim, name="house_cap"))
	hard.append(geo.box((1.4, 0.1, 1.2), (-1.6, back - 0.33, 4.2), mat=dark, name="window"))
	for k in range(3):
		hard.append(geo.box((1.5, 0.06, 0.22), (-1.6, back - 0.4, 3.85 + k * 0.35), (0, 0, rnd.uniform(-6, 6)), mat=board, name="boards"))
	hard.append(geo.box((1.0, 0.1, 2.0), (1.8, back - 0.33, 1.0), mat=dark, name="back_door"))
	hard.append(geo.tube([(GW * 0.5 + 0.7, back - 0.35, 6.2), (GW * 0.5 + 0.7, back - 0.35, 0.2)], 0.06, mat=can_m, segments=8, name="downpipe"))

	# Raised beds on the three sides, full of flowers.
	beds = (((0, GD * 0.5 - 0.45), (GW - 0.6, 0.8)), ((-GW * 0.5 + 0.45, -0.2), (0.8, GD - 1.6)), ((GW * 0.5 - 0.45, -0.2), (0.8, GD - 1.6)))
	for bi, ((cx, cy), (sx, sy)) in enumerate(beds):
		hard.append(geo.box((sx, sy, 0.34), (cx, cy, 0.17), mat=board, bevel=0.02, name="bed"))
		parts.append(geo.box((sx - 0.1, sy - 0.1, 0.06), (cx, cy, 0.34), mat=soil, name="bed_soil"))
		n = int(sx * sy * 9)
		for k in range(n):
			x = cx + rnd.uniform(-sx * 0.42, sx * 0.42)
			y = cy + rnd.uniform(-sy * 0.42, sy * 0.42)
			h = rnd.uniform(0.25, 0.55)
			stem = geo.cone(0.035, h, (x, y, 0.37 + h * 0.5), (rnd.uniform(-12, 12), rnd.uniform(-12, 12), 0), mat=leaf_dark, segments=4, name="stem")
			geo.tag(stem, "sway", "foliage")
			parts.append(stem)
			m = (cream, yellow, pink, cream)[k % 4]
			f = geo.blob((0.09, 0.09, 0.05), (x, y, 0.37 + h), mat=m, subdivisions=1, lumpy=0.3, seed=k + bi * 100, name="flower")
			geo.tag(f, "sway", "foliage")
			parts.append(f)
		for k in range(int(n * 0.4)):
			x = cx + rnd.uniform(-sx * 0.4, sx * 0.4)
			y = cy + rnd.uniform(-sy * 0.4, sy * 0.4)
			l = geo.blob((0.16, 0.14, 0.1), (x, y, 0.45), mat=leaf, subdivisions=1, lumpy=0.4, seed=k + 500 + bi * 50, name="leaves")
			geo.tag(l, "sway", "foliage")
			parts.append(l)

	# A low picket fence along the front, its gate open in the middle; the arch over it.
	front = -GD * 0.5
	for side in (-1, 1):
		x0, x1 = side * 0.75, side * GW * 0.5
		hard.append(geo.box((abs(x1 - x0), 0.05, 0.08), ((x0 + x1) * 0.5, front, 0.55), mat=wood_grey, name="fence_rail"))
		hard.append(geo.box((abs(x1 - x0), 0.05, 0.08), ((x0 + x1) * 0.5, front, 0.25), mat=wood_grey, name="fence_rail"))
		k = 0
		x = x0
		while abs(x) <= abs(x1) + 0.01:
			hard.append(geo.box((0.09, 0.04, 0.8), (x, front - 0.03, 0.4), (0, rnd.uniform(-4, 4), 0), mat=wood_grey, name="picket"))
			x += side * 0.28
			k += 1
	hard.append(geo.box((0.7, 0.04, 0.7), (0.95, front - 0.45, 0.4), (0, 0, -60), mat=wood_grey, name="gate"))
	arch = [(-0.75 + 1.5 * t, front, 1.9 + 0.5 * math.sin(math.pi * t)) for t in [i / 10.0 for i in range(11)]]
	for side in (-0.75, 0.75):
		hard.append(geo.tube([(side, front, 0.0), (side, front, 1.95)], 0.04, mat=wood, segments=5, name="arch_post"))
	hard.append(geo.tube(arch, 0.035, mat=wood, segments=5, name="arch"))
	for k, p in enumerate(arch[1:-1]):
		l = geo.blob((0.2, 0.15, 0.16), p, mat=leaf if k % 2 else leaf_dark, subdivisions=1, lumpy=0.4, seed=k + 900, name="arch_leaves")
		geo.tag(l, "sway", "foliage")
		parts.append(l)
		if k % 2 == 0:
			parts.append(geo.blob((0.07, 0.07, 0.05), (p[0], p[1] - 0.15, p[2]), mat=cream, subdivisions=1, seed=k + 950, name="arch_flower"))

	# A bench by the right bed, a watering can beside it; the seed jar goes on the bench.
	bx, by = 1.6, 0.9
	hard.append(geo.box((1.3, 0.4, 0.06), (bx, by, 0.45), mat=wood, bevel=0.01, name="bench_top"))
	for sx in (-0.55, 0.55):
		hard.append(geo.box((0.08, 0.34, 0.42), (bx + sx, by, 0.21), mat=wood_grey, name="bench_leg"))
	parts.append(geo.cylinder(0.14, 0.3, (bx - 0.95, by - 0.2, 0.15), mat=can_m, segments=14, name="can"))
	parts.append(geo.tube([(bx - 0.85, by - 0.2, 0.2), (bx - 0.62, by - 0.2, 0.36)], 0.025, mat=can_m, segments=5, name="spout"))

	# Moss in the corners, and the spores that come to rest here.
	for k, (x, y) in enumerate(((-GW * 0.5, GD * 0.5), (GW * 0.5, GD * 0.5), (-GW * 0.5, front), (GW * 0.5, front))):
		parts.append(geo.blob((0.5, 0.4, 0.14), (x, y, 0.1), mat=moss, subdivisions=1, lumpy=0.4, seed=k + 60, name="corner_moss"))
	for k in range(10):
		g = geo.blob(0.05, (rnd.uniform(-2.5, 2.5), rnd.uniform(-1.5, 1.8), rnd.uniform(0.6, 2.2)), mat=glow, subdivisions=1, name="spore")
		geo.tag(g, "pulse")
		parts.append(g)

	for i, p in enumerate(hard):
		geo.moss_mask(p, seed=i + 7)
	parts += hard

	res = pipeline.static("flower_garden", parts, size=1024)
	res["preview_views"] = (45.0, 135.0)
	return res
