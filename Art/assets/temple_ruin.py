# The old temple site in the sleeping city (ContentDesign.md 6.7), where an ember that never went out is found
# for the home's lantern: a raised stone platform with steps toward the camera (-Y), what is left of a small hall
# on it (two red pillars still standing, a third fallen, a slab of tiled roof slid down one corner), a three-tier
# stone pagoda to one side, and at the foot of the steps a stone lantern whose fire box is where the ember lies.
# A pine leans over it all; moss on the stones.
import math

from gse import geo, mat, pipeline


def build():
	stone = mat.make("temple_stone", (0.52, 0.51, 0.47), pattern="stone", rough=0.93, bump=0.5, grime=0.6, edge=0.3)
	stone_dark = mat.make("temple_stone_dark", (0.40, 0.40, 0.37), pattern="stone", rough=0.93, bump=0.5, grime=0.6)
	pillar = mat.make("temple_pillar", (0.50, 0.22, 0.16), pattern="wood", rough=0.8, bump=0.3, grime=0.5, edge=0.2)
	beam = mat.make("temple_beam", (0.26, 0.38, 0.32), pattern="wood", rough=0.85, bump=0.3, grime=0.5)
	giwa = mat.get("giwa")
	dark = mat.make("temple_dark", (0.06, 0.06, 0.055), rough=0.95, grime=0.0, edge=0.0, bump=0.0)
	bark = mat.get("bark")
	pine = mat.get("pine")
	moss = mat.get("moss")
	moss_dark = mat.get("moss_dark")
	leaf = mat.get("leaf")
	rnd = geo.rng(111)

	parts = []
	hard = []

	# The platform and its steps down toward the camera.
	hard.append(geo.box((7.0, 5.4, 0.7), (0, 0.6, 0.35), mat=stone, bevel=0.05, name="platform"))
	for k in range(3):
		hard.append(geo.box((2.4, 0.4, 0.7 - k * 0.23), (0, -2.3 - k * 0.38, (0.7 - k * 0.23) * 0.5), mat=stone_dark, bevel=0.03, name="step"))

	# The hall: two pillars standing, a lintel between them, a third pillar fallen across the floor, the roof slid off.
	# One pillar whole, the other snapped halfway; the beam they held lies across the floor between them.
	for x, h in ((-2.2, 3.0), (2.2, 1.7)):
		hard.append(geo.cylinder(0.2, h, (x, -0.6, 0.7 + h * 0.5), mat=pillar, segments=12, name="pillar"))
		hard.append(geo.cylinder(0.32, 0.18, (x, -0.6, 0.79), mat=stone_dark, segments=12, name="pillar_base"))
	hard.append(geo.cone(0.2, 0.35, (2.2, -0.6, 0.7 + 1.7 + 0.12), (8, -14, 0), mat=pillar, segments=6, name="pillar_break"))
	hard.append(geo.box((4.6, 0.3, 0.32), (-0.2, 0.3, 0.86), (0, 0, -16), mat=beam, bevel=0.02, name="fallen_beam"))
	hard.append(geo.cylinder(0.2, 3.0, (0.4, 1.7, 0.9), (0, 90, 18), mat=pillar, segments=12, name="fallen_pillar"))
	roof = geo.box((3.4, 2.6, 0.18), (2.6, 2.0, 1.4), (24, -14, 8), mat=giwa, bevel=0.03, name="roof_slab")
	hard.append(roof)
	for k in range(6):
		hard.append(geo.box((0.3, 0.42, 0.08), (rnd.uniform(-2.6, 2.6), rnd.uniform(0.0, 2.8), 0.74), (0, 0, rnd.uniform(0, 180)),
							mat=giwa, name="tile"))

	# A three-tier stone pagoda to the left.
	px, py = -2.6, 1.9
	hard.append(geo.box((1.1, 1.1, 0.5), (px, py, 0.95), mat=stone, bevel=0.03, name="pagoda_base"))
	z = 1.2
	for k in range(3):
		s = 0.8 - k * 0.15
		hard.append(geo.box((s * 0.75, s * 0.75, 0.42), (px, py, z + 0.21), mat=stone, bevel=0.02, name="pagoda_body"))
		hard.append(geo.box((s * 1.25, s * 1.25, 0.12), (px, py, z + 0.48), mat=stone_dark, bevel=0.03, name="pagoda_roof"))
		z += 0.55
	hard.append(geo.cylinder(0.06, 0.4, (px, py, z + 0.2), mat=stone_dark, segments=8, name="pagoda_spire"))

	# The stone lantern at the foot of the steps, its fire box open toward the camera; the ember lies inside.
	lx, ly = 1.9, -3.0
	hard.append(geo.box((0.7, 0.7, 0.2), (lx, ly, 0.1), mat=stone, bevel=0.02, name="lantern_foot"))
	hard.append(geo.cylinder(0.12, 0.85, (lx, ly, 0.62), mat=stone, segments=8, name="lantern_post"))
	hard.append(geo.box((0.62, 0.62, 0.12), (lx, ly, 1.1), mat=stone, bevel=0.02, name="lantern_ledge"))
	hard.append(geo.box((0.46, 0.46, 0.44), (lx, ly, 1.38), mat=stone, bevel=0.02, name="lantern_box"))
	hard.append(geo.box((0.24, 0.05, 0.26), (lx, ly - 0.22, 1.38), mat=dark, name="fire_window"))
	hard.append(geo.cone(0.5, 0.32, (lx, ly, 1.76), mat=stone_dark, segments=8, name="lantern_cap"))

	# A pine leaning over the hall from behind.
	trunk = [(3.3, 3.3, 0.0), (3.0, 2.9, 2.5), (2.2, 2.3, 4.8), (1.4, 1.8, 6.4)]
	parts.append(geo.tube(trunk, [0.32, 0.26, 0.2, 0.14], mat=bark, segments=8, name="pine_trunk"))
	for k, (cx, cy, cz, r) in enumerate(((1.3, 1.7, 6.6, 1.5), (2.4, 2.3, 5.6, 1.2), (0.5, 1.2, 6.2, 1.0), (1.9, 1.0, 6.9, 0.9))):
		c = geo.blob((r, r * 0.9, r * 0.45), (cx, cy, cz), mat=pine, subdivisions=2, lumpy=0.4, seed=k + 5, name="pine_crown")
		geo.tag(c, "sway", "foliage")
		parts.append(c)

	# Moss on the platform's edges and steps, grass in the cracks.
	for k in range(14):
		x = rnd.uniform(-3.3, 3.3)
		y = rnd.choice((-2.1, 3.3)) if k % 2 else rnd.uniform(-2.1, 3.3)
		m = geo.blob((0.45, 0.35, 0.1), (x, y, 0.72), mat=moss if k % 3 else moss_dark, subdivisions=1, lumpy=0.4, seed=k + 20, name="moss")
		geo.tag(m, "pulse")
		parts.append(m)
	for k in range(10):
		g = geo.cone(0.05, 0.35, (rnd.uniform(-3.4, 3.4), rnd.uniform(-3.6, -2.2), 0.18), (rnd.uniform(-20, 20), rnd.uniform(-20, 20), 0),
					 mat=leaf, segments=4, name="grass")
		geo.tag(g, "sway", "foliage")
		parts.append(g)

	for i, p in enumerate(hard):
		geo.moss_mask(p, seed=i + 11)
	parts += hard

	res = pipeline.static("temple_ruin", parts, size=1024)
	res["preview_views"] = (45.0, 135.0)
	return res
