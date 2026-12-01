# A pickup (ContentDesign.md 6.7): the pulley and well rope taken from the water tower for the home's well. An
# iron-bound wooden pulley wheel in its rusted yoke, with a coil of hemp rope round it. Spins and hovers.
import math

from gse import geo, mat, pipeline


def build():
	wood = mat.get("wood")
	iron = mat.make("pulley_iron", (0.33, 0.27, 0.22), pattern="rust", rough=0.65, bump=0.3, amount=0.75)
	rope = mat.make("pulley_rope", (0.62, 0.52, 0.36), pattern="cloth", rough=0.95, bump=0.5, grime=0.4)
	parts = []
	parts.append(geo.cylinder(0.17, 0.08, (0, 0, 0.34), (90, 0, 0), mat=wood, segments=18, name="wheel"))
	parts.append(geo.cylinder(0.18, 0.025, (0, 0.045, 0.34), (90, 0, 0), mat=iron, segments=18, name="rim"))
	parts.append(geo.cylinder(0.18, 0.025, (0, -0.045, 0.34), (90, 0, 0), mat=iron, segments=18, name="rim"))
	parts.append(geo.cylinder(0.035, 0.16, (0, 0, 0.34), (90, 0, 0), mat=iron, segments=8, name="axle"))
	yoke = [(0.0, 0.09, 0.34), (0.0, 0.09, 0.58), (0.0, -0.09, 0.58), (0.0, -0.09, 0.34)]
	parts.append(geo.tube(yoke, 0.02, mat=iron, segments=5, name="yoke"))
	parts.append(geo.tube([(0, 0, 0.58), (0, 0, 0.66)], 0.03, mat=iron, segments=6, name="hook"))
	for k in range(3):
		r = 0.2 + k * 0.03
		pts = [(math.cos(a) * r, math.sin(a) * r * 0.35, 0.12 + 0.03 * k + 0.02 * math.sin(a * 3)) for a in [i / 20.0 * 2 * math.pi for i in range(21)]]
		parts.append(geo.tube(pts, 0.022, mat=rope, segments=6, name="coil"))
	parts.append(geo.tube([(0.17, 0.0, 0.34), (0.2, 0.0, 0.2), (0.22, 0.02, 0.13)], 0.02, mat=rope, segments=6, name="rope_end"))
	for p in parts:
		geo.tag(p, "spin", "hover")
	return pipeline.static("pulley", parts, size=256)
