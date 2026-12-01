# The hardware shop in the sleeping city (ContentDesign.md 6.7), where the toolbox for the home's shelter is found:
# a one-storey shop of painted block with a flat roof, its roller shutter stuck half up over the dark inside, a faded
# blue sign board reading 「철물」, and what it sold still standing out front: shovels and a rake against the wall,
# a ladder, a stack of pipes, crates. Moss on the roof edge and along the foot. The front faces the camera (-Y).
from gse import geo, mat, pipeline

W = 7.0
D = 5.0
H = 3.4


def build():
	wall = mat.make("hw_wall", (0.62, 0.60, 0.55), pattern="plaster", rough=0.9, bump=0.3, grime=0.6, edge=0.25)
	trim = mat.make("hw_trim", (0.45, 0.44, 0.41), pattern="concrete", rough=0.9, bump=0.35, grime=0.5)
	shutter = mat.make("hw_shutter", (0.48, 0.50, 0.50), pattern="rust", rough=0.7, bump=0.35, amount=0.6)
	sign = mat.make("hw_sign", (0.20, 0.36, 0.55), pattern="plaster", rough=0.85, bump=0.1, grime=0.5, edge=0.1)
	letters = mat.make("hw_letters", (0.88, 0.86, 0.78), rough=0.9, grime=0.3, edge=0.0, bump=0.0)
	dark = mat.make("hw_dark", (0.06, 0.06, 0.055), rough=0.95, grime=0.0, edge=0.0, bump=0.0)
	iron = mat.make("hw_iron", (0.32, 0.28, 0.24), pattern="rust", rough=0.7, bump=0.3, amount=0.7)
	wood = mat.get("wood")
	wood_dark = mat.get("wood_dark")
	moss = mat.get("moss")
	moss_dark = mat.get("moss_dark")
	leaf = mat.get("leaf")
	rnd = geo.rng(83)

	parts = []
	hard = []
	front = -D * 0.5

	hard.append(geo.box((W + 0.3, D + 0.3, 0.25), (0, 0, 0.12), mat=trim, name="footing"))
	hard.append(geo.box((W, D, H), (0, 0, 0.25 + H * 0.5), mat=wall, bevel=0.04, name="walls"))
	hard.append(geo.box((W + 0.4, D + 0.4, 0.25), (0, 0, 0.25 + H + 0.12), mat=trim, bevel=0.03, name="roof_slab"))

	# The shop front: a dark opening, the shutter rolled half down, its box above.
	hard.append(geo.box((4.6, 0.12, 2.5), (-0.7, front - 0.02, 1.5), mat=dark, name="opening"))
	for k in range(9):
		hard.append(geo.box((4.6, 0.05, 0.13), (-0.7, front - 0.08, 2.72 - k * 0.135), mat=shutter, name="slat"))
	hard.append(geo.box((4.8, 0.32, 0.3), (-0.7, front - 0.16, 2.8), mat=shutter, bevel=0.03, name="shutter_box"))
	hard.append(geo.box((0.9, 0.08, 2.1), (2.6, front - 0.02, 1.3), mat=dark, name="side_door"))

	# The sign board across the top, its letters faded but still there.
	hard.append(geo.box((5.2, 0.14, 0.72), (-0.5, front - 0.12, 3.3), mat=sign, bevel=0.02, name="sign"))
	t = geo.text("철 물", 0.5, (-0.5, front - 0.21, 3.3), (90, 0, 0), mat=letters, depth=0.02, name="sign_text")
	parts.append(t)

	# What it sold, out front: two shovels and a rake against the wall, a ladder, pipes on blocks, crates.
	for i, x in enumerate((-2.9, -2.6)):
		parts.append(geo.tube([(x, front - 0.35, 0.3), (x + 0.1, front - 0.08, 1.75)], 0.025, mat=wood, segments=5, name="handle"))
		parts.append(geo.box((0.24, 0.04, 0.3), (x - 0.02, front - 0.38, 0.22), (-18, 0, 0), mat=iron, name="blade"))
	parts.append(geo.tube([(-3.3, front - 0.4, 0.15), (-3.25, front - 0.08, 1.8)], 0.022, mat=wood_dark, segments=5, name="rake"))
	parts.append(geo.box((0.5, 0.05, 0.08), (-3.31, front - 0.42, 0.16), mat=iron, name="rake_head"))
	for side in (-0.22, 0.22):
		parts.append(geo.tube([(2.0 + side, front - 0.9, 0.0), (2.0 + side, front - 0.15, 2.6)], 0.03, mat=wood, segments=5, name="ladder"))
	for k in range(7):
		z = 0.3 + k * 0.33
		y = front - 0.9 + (z / 2.6) * 0.75
		parts.append(geo.tube([(1.78, y, z), (2.22, y, z)], 0.02, mat=wood, segments=4, name="ladder_rung"))
	for k in range(5):
		parts.append(geo.cylinder(0.06, 2.4, (0.9 + (k % 3) * 0.14, front - 1.3 - (k // 3) * 0.14, 0.3 + (k // 3) * 0.12), (0, 90, 8),
								  mat=iron, segments=8, name="pipe"))
	for i, (x, y, s) in enumerate(((3.0, front - 1.1, 0.55), (3.25, front - 1.6, 0.45), (3.05, front - 1.25, 0.4))):
		z = s * 0.5 if i < 2 else 0.55 + s * 0.5
		parts.append(geo.box((s, s * 0.8, s), (x, y, z), (0, 0, rnd.uniform(-15, 15)), mat=wood_dark, bevel=0.015, name="crate"))

	# Moss along the roof's edge and the foot, a few weeds through the step.
	for k in range(12):
		x = -W * 0.5 + (k + 0.5) * W / 12.0
		m = geo.blob((0.45, 0.35, 0.12), (x, front - 0.15, 0.25 + H + 0.28), mat=moss if k % 2 else moss_dark, subdivisions=1, lumpy=0.4,
					 seed=k + 10, name="roof_moss")
		geo.tag(m, "pulse")
		parts.append(m)
	for k in range(8):
		parts.append(geo.blob((0.5, 0.35, 0.16), (-W * 0.5 + 0.4 + k * 0.9, front - 0.2, 0.18), mat=moss, subdivisions=1, lumpy=0.4,
							  seed=k + 40, name="foot_moss"))
	for k in range(6):
		g = geo.cone(0.05, 0.4, (rnd.uniform(-3.0, 3.0), front - rnd.uniform(0.4, 1.4), 0.2), (rnd.uniform(-20, 20), rnd.uniform(-20, 20), 0),
					 mat=leaf, segments=4, name="weed")
		geo.tag(g, "sway", "foliage")
		parts.append(g)

	for i, p in enumerate(hard):
		geo.moss_mask(p, seed=i + 3)
	parts += hard

	res = pipeline.static("hardware_store", parts, size=1024)
	res["preview_views"] = (45.0, 135.0)
	return res
