# The yellow umbrella that Dohyeon's wife still holds where she fell asleep in the city (ContentDesign.md 6.7): an
# old eight-panel umbrella, open and tipped over on the ground beside her, its handle toward the camera, faded
# yellow with moss starting on its ribs. Lies still.
import math

from gse import geo, mat, pipeline


def build():
	canopy = mat.make("umbrella_yellow", (0.86, 0.70, 0.22), pattern="cloth", rough=0.75, bump=0.25, grime=0.45, edge=0.2)
	rib = mat.make("umbrella_rib", (0.30, 0.30, 0.30), rough=0.5, bump=0.1, metallic=0.5)
	handle = mat.get("wood_dark")
	moss = mat.get("moss")
	parts = []
	# The canopy as a shallow cone, tipped onto its side; the shaft runs out toward the camera.
	tilt = (68, 0, 20)
	parts.append(geo.cone(0.55, 0.32, (0.0, 0.05, 0.42), tilt, mat=canopy, segments=8, name="canopy", smooth=False))
	parts.append(geo.tube([(0.0, 0.1, 0.45), (0.12, -0.55, 0.12)], 0.012, mat=rib, segments=5, name="shaft"))
	parts.append(geo.tube([(0.12, -0.55, 0.12), (0.14, -0.62, 0.08), (0.2, -0.64, 0.04), (0.24, -0.6, 0.03)], 0.02, mat=handle,
						  segments=6, name="handle"))
	for k in range(3):
		a = k * 2.1
		parts.append(geo.blob((0.1, 0.08, 0.03), (math.cos(a) * 0.3, 0.2 + math.sin(a) * 0.1, 0.2 + 0.15 * k), mat=moss, subdivisions=1,
							  lumpy=0.4, seed=k + 2, name="moss"))
	return pipeline.static("umbrella", parts, size=256)
