# A pickup (ContentDesign.md 6.7): the ember that never went out, from the old temple's stone lantern, for the home's
# lantern. A small iron fire bowl on three feet with a glowing coal in a bed of ash; the game only lets it be seen
# and taken at night. Spins and hovers.
import math

from gse import geo, mat, pipeline


def build():
	iron = mat.make("ember_iron", (0.24, 0.22, 0.20), pattern="rust", rough=0.7, bump=0.3, amount=0.6)
	ash = mat.make("ember_ash", (0.42, 0.40, 0.37), rough=0.98, bump=0.4, grime=0.2)
	coal = mat.get("lamp_glow")
	parts = []
	parts.append(geo.lathe([(0.0, 0.0), (0.14, 0.0), (0.18, 0.06), (0.19, 0.12), (0.17, 0.13)], (0, 0, 0.2), mat=iron, segments=18,
						   name="bowl", close_top=False))
	for k in range(3):
		a = k / 3.0 * 2.0 * math.pi
		parts.append(geo.tube([(math.cos(a) * 0.1, math.sin(a) * 0.1, 0.21), (math.cos(a) * 0.15, math.sin(a) * 0.15, 0.1)], 0.015,
							  mat=iron, segments=4, name="foot"))
	parts.append(geo.cylinder(0.16, 0.04, (0, 0, 0.3), mat=ash, segments=16, name="ash"))
	for k, (x, y, s) in enumerate(((0.0, 0.0, 0.07), (0.06, 0.03, 0.045), (-0.05, -0.04, 0.05))):
		g = geo.blob((s, s * 0.9, s * 0.7), (x, y, 0.34), mat=coal, subdivisions=2, lumpy=0.4, seed=k + 3, name="coal")
		geo.tag(g, "pulse")
		parts.append(g)
	for p in parts:
		geo.tag(p, "spin", "hover")
	return pipeline.static("ember", parts, size=256)
