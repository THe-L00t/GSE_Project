# A pickup (ContentDesign.md 6.7): the toolbox from the hardware shop, for mending the home's shelter. A chipped red
# steel box with a fold-down handle and latches, a hammer's head and a saw's handle showing over the lid. Spins
# and hovers.
from gse import geo, mat, pipeline


def build():
	paint = mat.make("toolbox_red", (0.62, 0.20, 0.16), pattern="rust", rough=0.55, bump=0.2, amount=0.35)
	steel = mat.make("toolbox_steel", (0.45, 0.46, 0.46), pattern="rust", rough=0.45, bump=0.15, amount=0.3, metallic=0.6)
	wood = mat.get("wood")
	parts = []
	parts.append(geo.box((0.46, 0.22, 0.2), (0, 0, 0.22), mat=paint, bevel=0.015, name="box"))
	parts.append(geo.box((0.48, 0.24, 0.04), (0, 0, 0.33), mat=paint, bevel=0.01, name="lid"))
	for x in (-0.15, 0.15):
		parts.append(geo.box((0.04, 0.02, 0.05), (x, -0.12, 0.3), mat=steel, name="latch"))
	parts.append(geo.tube([(-0.14, 0, 0.35), (-0.12, 0, 0.43), (0.12, 0, 0.43), (0.14, 0, 0.35)], 0.014, mat=steel, segments=5, name="handle"))
	parts.append(geo.box((0.11, 0.04, 0.04), (0.17, 0.05, 0.4), (0, 0, 20), mat=steel, name="hammer_head"))
	parts.append(geo.tube([(0.17, 0.05, 0.4), (0.05, 0.07, 0.36)], 0.012, mat=wood, segments=5, name="hammer_shaft"))
	parts.append(geo.box((0.08, 0.03, 0.06), (-0.18, 0.06, 0.39), (0, 0, -15), mat=wood, bevel=0.01, name="saw_grip"))
	for p in parts:
		geo.tag(p, "spin", "hover")
	return pipeline.static("toolbox", parts, size=256)
