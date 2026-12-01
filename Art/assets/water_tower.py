# The old water tower in the sleeping city (ContentDesign.md 6.7), where the pulley and rope for the home's well are
# found: a round concrete shaft with a wider tank on top, an iron ladder up the side, a rusted pipe down to a valve
# at the foot, the door at the bottom toward the camera. Moss rings the tank's lip, a vine climbs the shaft, and
# a few spores hang thick round its foot, where the air is heavier than anywhere else in the city.
import math

from gse import geo, mat, pipeline

SHAFT_R = 1.5
SHAFT_H = 6.8
TANK_R = 2.4
TANK_H = 2.3


def build():
	concrete = mat.make("tower_concrete", (0.50, 0.49, 0.45), pattern="concrete", rough=0.92, bump=0.4, grime=0.6, edge=0.25)
	tank_m = mat.make("tower_tank", (0.56, 0.55, 0.50), pattern="concrete", rough=0.9, bump=0.35, grime=0.55, edge=0.3)
	iron = mat.make("tower_iron", (0.34, 0.27, 0.22), pattern="rust", rough=0.7, bump=0.3, amount=0.8)
	door_m = mat.make("tower_door", (0.30, 0.38, 0.40), pattern="rust", rough=0.75, bump=0.25, amount=0.5)
	dark = mat.make("tower_dark", (0.07, 0.07, 0.065), rough=0.95, grime=0.0, edge=0.0, bump=0.0)
	vine = mat.get("bark")
	leaf = mat.get("leaf")
	leaf_dark = mat.get("leaf_dark")
	moss = mat.get("moss")
	moss_dark = mat.get("moss_dark")
	glow = mat.get("spore_glow")
	rnd = geo.rng(71)

	parts = []
	hard = []

	hard.append(geo.cylinder(SHAFT_R + 0.25, 0.4, (0, 0, 0.2), mat=concrete, segments=24, name="footing"))
	hard.append(geo.cylinder(SHAFT_R, SHAFT_H, (0, 0, 0.4 + SHAFT_H * 0.5), mat=concrete, segments=24, name="shaft"))
	z_tank = 0.4 + SHAFT_H
	hard.append(geo.cylinder(TANK_R, 0.35, (0, 0, z_tank + 0.17), mat=tank_m, segments=28, radius_top=TANK_R + 0.1, name="tank_floor"))
	hard.append(geo.cylinder(TANK_R + 0.1, TANK_H, (0, 0, z_tank + 0.35 + TANK_H * 0.5), mat=tank_m, segments=28, name="tank"))
	hard.append(geo.cone(TANK_R + 0.25, 0.9, (0, 0, z_tank + 0.35 + TANK_H + 0.45), mat=concrete, segments=28, name="roof"))
	for k in range(3):
		z = 1.6 + k * 2.0
		hard.append(geo.cylinder(SHAFT_R + 0.04, 0.12, (0, 0, z), mat=tank_m, segments=24, name="band"))

	# The door at the foot, toward the camera (-Y), ajar on its dark inside.
	hard.append(geo.box((1.0, 0.1, 1.9), (0.0, -SHAFT_R - 0.02, 1.35), mat=dark, name="doorway"))
	hard.append(geo.box((0.55, 0.06, 1.8), (-0.35, -SHAFT_R - 0.28, 1.32), (0, 0, -38), mat=door_m, bevel=0.01, name="door"))

	# An iron ladder up the side facing east (+X), with hoops in its upper half.
	for side in (-0.22, 0.22):
		hard.append(geo.tube([(SHAFT_R + 0.18, side, 0.4), (SHAFT_R + 0.18, side, z_tank + 0.2)], 0.025, mat=iron, segments=5, name="rail"))
	for k in range(int((z_tank - 0.6) / 0.32)):
		z = 0.7 + k * 0.32
		hard.append(geo.tube([(SHAFT_R + 0.18, -0.22, z), (SHAFT_R + 0.18, 0.22, z)], 0.018, mat=iron, segments=4, name="rung"))
	for k in range(4):
		z = z_tank - 3.2 + k * 0.8
		pts = [(SHAFT_R + 0.18 + 0.32 * math.cos(a), 0.36 * math.sin(a), z) for a in [math.pi * (-0.5 + i / 8.0) for i in range(9)]]
		hard.append(geo.tube(pts, 0.016, mat=iron, segments=4, name="hoop"))

	# The pipe down the front-left to a valve wheel at the foot; a puddle where it has dripped for years.
	pipe = [(-0.9, -SHAFT_R * 0.75 - 0.15, z_tank), (-0.9, -SHAFT_R * 0.75 - 0.15, 0.9), (-1.2, -SHAFT_R - 0.6, 0.5), (-1.2, -SHAFT_R - 1.2, 0.5)]
	hard.append(geo.tube(pipe, 0.09, mat=iron, segments=8, name="pipe"))
	hard.append(geo.cylinder(0.22, 0.04, (-1.2, -SHAFT_R - 0.9, 0.78), (0, 0, 0), mat=iron, segments=12, name="valve"))
	parts.append(geo.blob((0.9, 0.6, 0.02), (-1.3, -SHAFT_R - 1.5, 0.02), mat=dark, subdivisions=2, lumpy=0.3, seed=3, name="puddle"))

	# Moss along the tank's lip and the footing; a vine up the shaft's front.
	for k in range(10):
		a = k / 10.0 * 2.0 * math.pi
		m = geo.blob((0.55, 0.45, 0.12), (math.cos(a) * (TANK_R + 0.1), math.sin(a) * (TANK_R + 0.1), z_tank + 0.35 + TANK_H),
					 mat=moss if k % 2 == 0 else moss_dark, subdivisions=1, lumpy=0.35, seed=k + 30, name="lip_moss")
		geo.tag(m, "pulse")
		parts.append(m)
	for k in range(8):
		a = k / 8.0 * 2.0 * math.pi + 0.3
		parts.append(geo.blob((0.5, 0.4, 0.18), (math.cos(a) * (SHAFT_R + 0.3), math.sin(a) * (SHAFT_R + 0.3), 0.35),
							  mat=moss, subdivisions=1, lumpy=0.4, seed=k + 50, name="foot_moss"))
	pts = []
	for k in range(13):
		t = k / 12.0
		a = -math.pi * 0.62 + 1.6 * math.sin(t * 3.0)
		pts.append((math.cos(a) * (SHAFT_R + 0.05), math.sin(a) * (SHAFT_R + 0.05), 0.4 + 6.0 * t))
	parts.append(geo.tube(pts, [0.06 * (1.0 - 0.6 * k / 12.0) for k in range(13)], mat=vine, segments=4, name="vine"))
	for k in range(1, 13):
		size = rnd.uniform(0.25, 0.42) * (1.0 - 0.4 * k / 12.0)
		c = geo.blob((size, size * 0.8, size), pts[k], mat=leaf if rnd.random() < 0.6 else leaf_dark, subdivisions=1, lumpy=0.4,
					 seed=k + 70, name="vine_leaves")
		geo.tag(c, "sway", "foliage")
		parts.append(c)

	# The spores hang thick round its foot.
	for k in range(14):
		a = rnd.uniform(0.0, 2.0 * math.pi)
		r = rnd.uniform(SHAFT_R + 0.6, SHAFT_R + 3.0)
		g = geo.blob(0.06, (math.cos(a) * r, math.sin(a) * r, rnd.uniform(0.3, 2.4)), mat=glow, subdivisions=1, name="spore")
		geo.tag(g, "pulse")
		parts.append(g)

	for i, p in enumerate(hard):
		geo.moss_mask(p, seed=i + 5)
	parts += hard

	res = pipeline.static("water_tower", parts, size=1024)
	res["preview_views"] = (45.0, 135.0)
	return res
