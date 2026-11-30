# A pickup (ContentDesign.md 6.7): the seed jar from Yeoul's flower garden, for the home's vegetable bed. A small
# brown earthenware jar, its mouth covered with a cloth tied round with string, a paper label in a child's hand
# glued to its belly. Spins and hovers.
from gse import geo, mat, pipeline


def build():
	onggi = mat.get("onggi")
	cloth = mat.make("seedjar_cloth", (0.78, 0.72, 0.56), pattern="cloth", rough=0.95, bump=0.4)
	string = mat.make("seedjar_string", (0.45, 0.32, 0.22), rough=0.9, bump=0.2)
	label = mat.get("paper")
	parts = []
	parts.append(geo.lathe([(0.0, 0.0), (0.09, 0.0), (0.15, 0.08), (0.17, 0.2), (0.14, 0.31), (0.08, 0.36), (0.085, 0.4)],
						   (0, 0, 0.1), mat=onggi, segments=20, name="jar", close_top=False))
	parts.append(geo.blob((0.12, 0.12, 0.05), (0, 0, 0.51), mat=cloth, subdivisions=2, lumpy=0.3, seed=4, name="cover"))
	parts.append(geo.cylinder(0.092, 0.02, (0, 0, 0.47), mat=string, segments=16, name="tie"))
	parts.append(geo.box((0.1, 0.01, 0.08), (0, -0.165, 0.3), (8, 0, 0), mat=label, name="label"))
	for p in parts:
		geo.tag(p, "spin", "hover")
	return pipeline.static("seed_jar", parts, size=256)
