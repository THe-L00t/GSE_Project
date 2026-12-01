# The opening cinema: the dawn the spores first crossed into Mulangae village, about 41 s at 24 fps (timing.py).
#   blender -b --factory-startup --python Art/cinema/opening.py -- [--frames 1-995|1,120,300] [--scale 100] [--out DIR] [--samples 48]
# The game's own assets are rebuilt from Art/assets with their modelled materials (the bake is skipped), placed where
# the game puts them. Ground, pond, mist and spores are made here. Every frame is posed and rendered on its own.
import importlib
import math
import os
import random
import sys
import time

ART = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, ART)
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import timing

import bpy
import numpy as np
from mathutils import Euler, Matrix, Quaternion, Vector

from gse import bake, core, geo, mat

FPS = 24
LAST = timing.FILM_LAST
OUT_DIR = os.path.join(ART, "cinema", "frames")


# ---- small math -------------------------------------------------------------------------------------------------

def clamp(x, a=0.0, b=1.0):
	return a if x < a else (b if x > b else x)


def smooth(a, b, x):
	t = clamp((x - a) / (b - a)) if b != a else (1.0 if x >= b else 0.0)
	return t * t * (3.0 - 2.0 * t)


def smoother(a, b, x):
	t = clamp((x - a) / (b - a)) if b != a else (1.0 if x >= b else 0.0)
	return t * t * t * (t * (t * 6.0 - 15.0) + 10.0)


def lerp(a, b, t):
	return a + (b - a) * t


def lerpv(a, b, t):
	return Vector(a).lerp(Vector(b), t)


def along(points, k):
	# The point a fraction k of the way along a polyline, by length.
	lengths = [(b - a).length for a, b in zip(points, points[1:])]
	d = k * sum(lengths)
	for a, b, n in zip(points, points[1:], lengths):
		if d <= n or b is points[-1]:
			return a.lerp(b, min(1.0, d / n) if n > 0 else 0.0)
		d -= n
	return points[-1].copy()


def np_smooth(a, b, x):
	t = np.clip((x - a) / (b - a), 0.0, 1.0)
	return t * t * (3 - 2 * t)


def film_seconds(story_frames):
	# Story frames to seconds of film (timing.py), for whole arrays at once.
	s = [k[1] for k in timing.KNOTS]
	fl = [k[0] for k in timing.KNOTS]
	return np.interp(np.clip(story_frames, 1, timing.STORY_LAST), s, fl) / FPS


def G(x, z, y=0.0):
	# A game position (x, y up, z toward the camera) in Blender space.
	return Vector((x, -z, y))


# ---- the game's assets, rebuilt with their modelled materials ---------------------------------------------------

_built = {}


def _no_bake(*args, **kwargs):
	return {"albedo": "", "normal": "", "mask": ""}


def _no_unwrap(obj, *args, **kwargs):
	if not obj.data.uv_layers:
		obj.data.uv_layers.new(name="UVMap")


bake.bake = _no_bake
bake.unwrap = _no_unwrap


def asset(name):
	# Builds an asset once and returns (visible objects, armature or None). Organic and mixed assets show their
	# modelled parts, which carry the real materials; the remeshed game mesh is hidden.
	if name in _built:
		return _built[name]
	t0 = time.time()
	module = importlib.import_module("assets." + name)
	res = module.build()
	arm = res.get("armature")
	low = res["mesh"]
	sources = [s for s in (res.get("sources") or []) if s is not None]
	if sources:
		shown = sources
		low.hide_render = True
		low.hide_viewport = True
		for s in sources:
			s.hide_render = False
			s.hide_viewport = False
			if arm is not None:
				m = s.modifiers.new("rig", 'ARMATURE')
				m.object = arm
				s.parent = arm
	else:
		shown = [low]
	# Building leaves the last game clip on the rig; the cinema poses every frame itself.
	if arm is not None and arm.animation_data is not None:
		arm.animation_data.action = None
	for o in shown:
		o.name = name + "_show" if len(shown) == 1 else o.name
	_built[name] = (shown, arm, res)
	print("CINEMA_ASSET %s %.1fs" % (name, time.time() - t0))
	return _built[name]


_holders = {}


def place(name, pos, yaw=0.0, scale=(1.0, 1.0, 1.0), unit=None):
	# A linked copy of a static asset under its own empty: pos in Blender space, yaw about Z, scale in game axes
	# (x, height, depth) over the asset's unit box when it has one.
	shown, arm, res = asset(name)
	unit = unit or res.get("unit")
	sx, sh, sd = scale
	if unit is not None:
		sx, sh, sd = sx / unit[0], sh / unit[1], sd / unit[2]
	holder = bpy.data.objects.new(name + "_at", None)
	core.link(holder)
	holder.location = pos
	holder.rotation_euler = (0.0, 0.0, yaw)
	holder.scale = (sx, sd, sh)
	key = name
	first = key not in _holders
	_holders.setdefault(key, 0)
	_holders[key] += 1
	for o in shown:
		if first:
			c = o
		else:
			c = o.copy()
			core.link(c)
		c.parent = holder
		c.matrix_parent_inverse = Matrix.Identity(4)
	return holder


# ---- the pond: one irregular shore shared by the ground, the water and the mist -----------------------------------

POND_C = G(-17.0, -15.0)
POND_YAW = 1.5
POND_A, POND_B = 9.8, 8.4
WATER_Z = -0.24


def pond_local(x, y):
	dx, dy = x - POND_C.x, y - POND_C.y
	c, s = math.cos(-POND_YAW), math.sin(-POND_YAW)
	return dx * c - dy * s, dx * s + dy * c


def pond_q(x, y):
	# 1 on the old shoreline (before the drought), below inside.
	u, v = pond_local(x, y)
	th = math.atan2(v / POND_B, u / POND_A)
	wob = 1.0 + 0.07 * math.sin(3 * th + 0.7) + 0.045 * math.sin(5 * th + 2.1) + 0.02 * math.sin(9 * th + 0.3)
	return math.sqrt((u / POND_A) ** 2 + (v / POND_B) ** 2) / wob


def basin(q):
	# Ground height inside the pond: a soft bank, then the bed.
	return -1.2 * smooth(1.0, 0.55, q)


def shore_point(direction, depth):
	# The point along a direction from the centre where the ground reaches a height (the water line, or a step back).
	d = Vector(direction).normalized()
	lo, hi = 0.0, 20.0
	for _ in range(40):
		mid = (lo + hi) * 0.5
		p = POND_C + d * mid
		if basin(pond_q(p.x, p.y)) < depth:
			lo = mid
		else:
			hi = mid
	return POND_C + d * lo


def ground_height(x, y):
	q = pond_q(x, y)
	h = basin(q) if q < 1.0 else 0.0
	# The back hill rises north of the houses to a ridge; the spores come over it.
	ridge = 15.0 * smooth(27.0, 62.0, y + 2.5 * math.sin(x * 0.11)) * (1.0 + 0.12 * math.sin(x * 0.07 + 1.0))
	h += ridge + 0.35 * math.sin(x * 0.21) * math.sin(y * 0.17) * smooth(-5.0, 30.0, y)
	# Gentle fields fall away to the south and west.
	h += 2.5 * smooth(-30.0, -70.0, y) + 3.0 * smooth(-40.0, -80.0, x) + 1.5 * smooth(45.0, 85.0, x)
	return h


# ---- materials made here ----------------------------------------------------------------------------------------

def node_mat(name):
	m = bpy.data.materials.new(name)
	m.use_nodes = True
	nt = m.node_tree
	for n in list(nt.nodes):
		nt.nodes.remove(n)
	out = nt.nodes.new("ShaderNodeOutputMaterial")
	return m, nt, out


def ground_material():
	m, nt, out = node_mat("cine_ground")
	N, L = nt.nodes.new, nt.links.new
	bsdf = N("ShaderNodeBsdfPrincipled")
	tc = N("ShaderNodeTexCoord")
	attr_mud = N("ShaderNodeAttribute")
	attr_mud.attribute_name = "mud"
	attr_wet = N("ShaderNodeAttribute")
	attr_wet.attribute_name = "wet"
	noise = N("ShaderNodeTexNoise")
	noise.inputs["Scale"].default_value = 0.45
	noise.inputs["Detail"].default_value = 6.0
	L(tc.outputs["Object"], noise.inputs["Vector"])
	fine = N("ShaderNodeTexNoise")
	fine.inputs["Scale"].default_value = 9.0
	fine.inputs["Detail"].default_value = 4.0
	L(tc.outputs["Object"], fine.inputs["Vector"])
	grass_ramp = N("ShaderNodeValToRGB")
	grass_ramp.color_ramp.elements[0].color = (0.055, 0.075, 0.032, 1)
	grass_ramp.color_ramp.elements[1].color = (0.16, 0.15, 0.065, 1)
	L(noise.outputs["Fac"], grass_ramp.inputs["Fac"])
	# Cracked dry mud: voronoi edges as dark cracks.
	vor = N("ShaderNodeTexVoronoi")
	vor.feature = 'DISTANCE_TO_EDGE'
	vor.inputs["Scale"].default_value = 5.5
	L(tc.outputs["Object"], vor.inputs["Vector"])
	crack = N("ShaderNodeMapRange")
	crack.inputs[1].default_value = 0.0
	crack.inputs[2].default_value = 0.05
	L(vor.outputs["Distance"], crack.inputs[0])
	mud_dry = N("ShaderNodeMix")
	mud_dry.data_type = 'RGBA'
	mud_dry.inputs[6].default_value = (0.11, 0.075, 0.045, 1)
	mud_dry.inputs[7].default_value = (0.30, 0.235, 0.165, 1)
	L(crack.outputs[0], mud_dry.inputs[0])
	mud_wet = N("ShaderNodeMix")
	mud_wet.data_type = 'RGBA'
	L(attr_wet.outputs["Fac"], mud_wet.inputs[0])
	L(mud_dry.outputs[2], mud_wet.inputs[6])
	mud_wet.inputs[7].default_value = (0.07, 0.05, 0.035, 1)
	mix = N("ShaderNodeMix")
	mix.data_type = 'RGBA'
	L(attr_mud.outputs["Fac"], mix.inputs[0])
	L(grass_ramp.outputs["Color"], mix.inputs[6])
	L(mud_wet.outputs[2], mix.inputs[7])
	L(mix.outputs[2], bsdf.inputs["Base Color"])
	rough = N("ShaderNodeMapRange")
	L(attr_wet.outputs["Fac"], rough.inputs[0])
	rough.inputs[3].default_value = 0.95
	rough.inputs[4].default_value = 0.35
	L(rough.outputs[0], bsdf.inputs["Roughness"])
	bump = N("ShaderNodeBump")
	bump.inputs["Strength"].default_value = 0.35
	hmix = N("ShaderNodeMath")
	hmix.operation = 'ADD'
	L(fine.outputs["Fac"], hmix.inputs[0])
	cr = N("ShaderNodeMath")
	cr.operation = 'MULTIPLY'
	L(crack.outputs[0], cr.inputs[0])
	L(attr_mud.outputs["Fac"], cr.inputs[1])
	L(cr.outputs[0], hmix.inputs[1])
	L(hmix.outputs[0], bump.inputs["Height"])
	L(bump.outputs["Normal"], bsdf.inputs["Normal"])
	L(bsdf.outputs[0], out.inputs["Surface"])
	return m


def grass_material():
	m, nt, out = node_mat("cine_grass")
	N, L = nt.nodes.new, nt.links.new
	bsdf = N("ShaderNodeBsdfPrincipled")
	attr = N("ShaderNodeAttribute")
	attr.attribute_name = "tip"
	tone = N("ShaderNodeAttribute")
	tone.attribute_name = "tone"
	ramp = N("ShaderNodeValToRGB")
	ramp.color_ramp.elements[0].color = (0.03, 0.05, 0.02, 1)
	ramp.color_ramp.elements[1].color = (0.20, 0.22, 0.08, 1)
	L(attr.outputs["Fac"], ramp.inputs["Fac"])
	dry = N("ShaderNodeMix")
	dry.data_type = 'RGBA'
	L(tone.outputs["Fac"], dry.inputs[0])
	L(ramp.outputs["Color"], dry.inputs[6])
	dry.inputs[7].default_value = (0.30, 0.25, 0.11, 1)
	L(dry.outputs[2], bsdf.inputs["Base Color"])
	bsdf.inputs["Roughness"].default_value = 0.7
	try:
		bsdf.inputs["Subsurface Weight"].default_value = 0.0
		bsdf.inputs["Transmission Weight"].default_value = 0.0
	except KeyError:
		pass
	L(bsdf.outputs[0], out.inputs["Surface"])
	return m


def water_material():
	m, nt, out = node_mat("cine_water")
	N, L = nt.nodes.new, nt.links.new
	bsdf = N("ShaderNodeBsdfPrincipled")
	bsdf.inputs["Base Color"].default_value = (0.012, 0.022, 0.024, 1)
	bsdf.inputs["Roughness"].default_value = 0.035
	bsdf.inputs["IOR"].default_value = 1.33
	try:
		bsdf.inputs["Specular IOR Level"].default_value = 0.75
	except KeyError:
		pass
	tc = N("ShaderNodeTexCoord")
	noise = N("ShaderNodeTexNoise")
	noise.inputs["Scale"].default_value = 1.6
	noise.inputs["Detail"].default_value = 3.0
	L(tc.outputs["Object"], noise.inputs["Vector"])
	bump = N("ShaderNodeBump")
	bump.inputs["Strength"].default_value = 0.04
	L(noise.outputs["Fac"], bump.inputs["Height"])
	L(bump.outputs["Normal"], bsdf.inputs["Normal"])
	L(bsdf.outputs[0], out.inputs["Surface"])
	m["noise"] = noise.name
	return m


def glow_material(name, color, strength):
	m, nt, out = node_mat(name)
	e = nt.nodes.new("ShaderNodeEmission")
	e.inputs["Color"].default_value = color
	e.inputs["Strength"].default_value = strength
	nt.links.new(e.outputs[0], out.inputs["Surface"])
	return m, e


SPORE = (0.36, 1.0, 0.80, 1.0)


# ---- the mist: three thin layers over the pond, as in the game (0.15, 0.42, 0.78 m) --------------------------------

class Mist:
	def __init__(self):
		m, nt, out = node_mat("cine_mist")
		N, L = nt.nodes.new, nt.links.new
		vol = N("ShaderNodeVolumePrincipled")
		vol.inputs["Color"].default_value = (0.80, 0.82, 0.86, 1)
		vol.inputs["Anisotropy"].default_value = 0.35
		tc = N("ShaderNodeTexCoord")
		sep = N("ShaderNodeSeparateXYZ")
		L(tc.outputs["Object"], sep.inputs[0])
		self.layers = []
		total = None
		for i, (h, w) in enumerate(((0.15, 0.10), (0.42, 0.12), (0.78, 0.16))):
			sub = N("ShaderNodeMath")
			sub.operation = 'SUBTRACT'
			L(sep.outputs["Z"], sub.inputs[0])
			sub.inputs[1].default_value = h
			sq = N("ShaderNodeMath")
			sq.operation = 'MULTIPLY'
			L(sub.outputs[0], sq.inputs[0])
			L(sub.outputs[0], sq.inputs[1])
			sc = N("ShaderNodeMath")
			sc.operation = 'MULTIPLY'
			L(sq.outputs[0], sc.inputs[0])
			sc.inputs[1].default_value = -1.0 / (w * w)
			ex = N("ShaderNodeMath")
			ex.operation = 'EXPONENT'
			L(sc.outputs[0], ex.inputs[0])
			k = N("ShaderNodeMath")
			k.operation = 'MULTIPLY'
			L(ex.outputs[0], k.inputs[0])
			k.inputs[1].default_value = 1.0
			self.layers.append(k)
			if total is None:
				total = k
			else:
				add = N("ShaderNodeMath")
				add.operation = 'ADD'
				L(total.outputs[0], add.inputs[0])
				L(k.outputs[0], add.inputs[1])
				total = add
		# Torn, drifting texture: 4D noise whose W the frame turns.
		self.noise = N("ShaderNodeTexNoise")
		self.noise.noise_dimensions = '4D'
		self.noise.inputs["Scale"].default_value = 0.22
		self.noise.inputs["Detail"].default_value = 5.0
		self.noise.inputs["Roughness"].default_value = 0.6
		self.drift = N("ShaderNodeMapping")
		L(tc.outputs["Object"], self.drift.inputs["Vector"])
		self.drift.inputs["Scale"].default_value = (1.0, 1.0, 3.0)
		L(self.drift.outputs[0], self.noise.inputs["Vector"])
		self.cut = N("ShaderNodeMapRange")
		L(self.noise.outputs["Fac"], self.cut.inputs[0])
		self.cut.inputs[1].default_value = 0.42
		self.cut.inputs[2].default_value = 0.70
		# Only over and near the pond: a mask painted in as an attribute of the volume box is not available,
		# so distance from the pond centre in the box's own space stands in.
		dist = N("ShaderNodeVectorMath")
		dist.operation = 'LENGTH'
		flat = N("ShaderNodeVectorMath")
		flat.operation = 'MULTIPLY'
		L(tc.outputs["Object"], flat.inputs[0])
		flat.inputs[1].default_value = (1.0 / POND_A, 1.0 / POND_B, 0.0)
		L(flat.outputs[0], dist.inputs[0])
		fade = N("ShaderNodeMapRange")
		L(dist.outputs["Value"], fade.inputs[0])
		fade.inputs[1].default_value = 1.45
		fade.inputs[2].default_value = 0.75
		m1 = N("ShaderNodeMath")
		m1.operation = 'MULTIPLY'
		L(total.outputs[0], m1.inputs[0])
		L(self.cut.outputs[0], m1.inputs[1])
		m2 = N("ShaderNodeMath")
		m2.operation = 'MULTIPLY'
		L(m1.outputs[0], m2.inputs[0])
		L(fade.outputs[0], m2.inputs[1])
		self.gain = N("ShaderNodeMath")
		self.gain.operation = 'MULTIPLY'
		L(m2.outputs[0], self.gain.inputs[0])
		self.gain.inputs[1].default_value = 2.0
		L(self.gain.outputs[0], vol.inputs["Density"])
		L(vol.outputs[0], out.inputs["Volume"])

		bpy.ops.mesh.primitive_cube_add(size=1.0)
		box = bpy.context.active_object
		box.name = "cine_mist"
		box.location = (POND_C.x, POND_C.y, WATER_Z)
		box.rotation_euler = (0.0, 0.0, POND_YAW)
		box.scale = (2 * POND_A * 1.6, 2 * POND_B * 1.6, 2.4)
		box.data.materials.append(m)
		# Object space of a scaled cube is -0.5..0.5; undo it in the shader with the mapping's own scale.
		self.drift.inputs["Scale"].default_value = (2 * POND_A * 1.6, 2 * POND_B * 1.6, 2.4)
		flat.inputs[1].default_value = (2 * 1.6, 2 * 1.6 * POND_A / POND_B, 0.0)
		self.zfix = N("ShaderNodeMapping")
		L(tc.outputs["Object"], self.zfix.inputs["Vector"])
		self.zfix.inputs["Scale"].default_value = (1.0, 1.0, 2.4)
		L(self.zfix.outputs[0], sep.inputs[0])
		self.box = box

	def set(self, frame, strengths, gain):
		self.noise.inputs["W"].default_value = frame * 0.006
		self.drift.inputs["Location"].default_value = (frame * 0.0035, frame * -0.0012, 0.0)
		for k, s in zip(self.layers, strengths):
			k.inputs[1].default_value = s
		self.gain.inputs[1].default_value = gain


# ---- spores: points the script moves every frame, drawn as glowing beads by a node group --------------------------

class Spores:
	def __init__(self, name, count, size_range, strength, seed):
		self.count = count
		mesh = bpy.data.meshes.new(name)
		mesh.vertices.add(count)
		mesh.attributes.new("size", 'FLOAT', 'POINT')
		self.obj = bpy.data.objects.new(name, mesh)
		core.link(self.obj)
		m, self.emit = glow_material(name + "_glow", SPORE, strength)
		ng = bpy.data.node_groups.new(name + "_beads", 'GeometryNodeTree')
		ng.interface.new_socket("Geometry", in_out='INPUT', socket_type='NodeSocketGeometry')
		ng.interface.new_socket("Geometry", in_out='OUTPUT', socket_type='NodeSocketGeometry')
		gi = ng.nodes.new("NodeGroupInput")
		go = ng.nodes.new("NodeGroupOutput")
		m2p = ng.nodes.new("GeometryNodeMeshToPoints")
		ico = ng.nodes.new("GeometryNodeMeshIcoSphere")
		ico.inputs["Radius"].default_value = 1.0
		ico.inputs["Subdivisions"].default_value = 1
		inst = ng.nodes.new("GeometryNodeInstanceOnPoints")
		attr = ng.nodes.new("GeometryNodeInputNamedAttribute")
		attr.data_type = 'FLOAT'
		attr.inputs["Name"].default_value = "size"
		setm = ng.nodes.new("GeometryNodeSetMaterial")
		setm.inputs["Material"].default_value = m
		L = ng.links.new
		L(gi.outputs[0], m2p.inputs["Mesh"])
		L(m2p.outputs[0], inst.inputs["Points"])
		L(ico.outputs["Mesh"], inst.inputs["Instance"])
		L(attr.outputs["Attribute"], inst.inputs["Scale"])
		L(inst.outputs[0], setm.inputs["Geometry"])
		L(setm.outputs[0], go.inputs[0])
		mod = self.obj.modifiers.new("beads", 'NODES')
		mod.node_group = ng
		rnd = np.random.default_rng(seed)
		self.rnd = rnd
		self.base_size = rnd.uniform(size_range[0], size_range[1], count).astype(np.float32)

	def write(self, pos, size):
		me = self.obj.data
		me.vertices.foreach_set("co", np.ascontiguousarray(pos, dtype=np.float32).reshape(-1))
		me.attributes["size"].data.foreach_set("value", np.ascontiguousarray(size, dtype=np.float32))
		me.update()


def flutter(seed, t, amp):
	# A slow wandering offset, the same every run.
	return Vector((amp * (math.sin(t * 1.3 + seed) + 0.5 * math.sin(t * 2.9 + seed * 2.1)),
				   amp * (math.sin(t * 1.1 + seed * 1.7) + 0.5 * math.sin(t * 3.3 + seed * 0.4)),
				   amp * 0.6 * math.sin(t * 1.9 + seed * 0.9)))


# ---- pose helpers for the two rigs ------------------------------------------------------------------------------

class Body:
	def __init__(self, module, arm):
		self.m = module
		self.arm = arm
		self.rest = {b[0]: b for b in module.BONES}

	def _q(self, r):
		return Euler([math.radians(a) for a in r], 'XYZ').to_quaternion()

	def fk(self, pose, root=(0, 0, 0)):
		out = {}
		for name, head, tail, parent in self.m.BONES:
			q = self._q(pose.get(name, (0, 0, 0)))
			if parent is None:
				out[name] = (Vector(head) + Vector(root), q)
			else:
				ph, pq = out[parent]
				out[name] = (ph + pq @ (Vector(head) - Vector(self.rest[parent][1])), pq @ q)
		return out

	def tip(self, pose, bone, root=(0, 0, 0)):
		h, q = self.fk(pose, root)[bone]
		return h + q @ (Vector(self.rest[bone][2]) - Vector(self.rest[bone][1]))

	def at(self, pose, bone, p, root=(0, 0, 0)):
		h, q = self.fk(pose, root)[bone]
		return h + q @ (Vector(p) - Vector(self.rest[bone][1]))

	def aim(self, pose, bone, want, root=(0, 0, 0)):
		rest = (Vector(self.rest[bone][2]) - Vector(self.rest[bone][1])).normalized()
		pq = self.fk(pose, root)[self.rest[bone][3]][1]
		e = rest.rotation_difference(pq.inverted() @ Vector(want).normalized()).to_euler('XYZ')
		pose[bone] = (math.degrees(e.x), math.degrees(e.y), math.degrees(e.z))
		return pose

	def level(self, pose, bone, root=(0, 0, 0)):
		e = self.fk(pose, root)[self.rest[bone][3]][1].inverted().to_euler('XYZ')
		pose[bone] = (math.degrees(e.x), math.degrees(e.y), math.degrees(e.z))
		return pose

	def reach(self, pose, upper, lower, target, pole, root=(0, 0, 0)):
		s = self.fk(pose, root)[upper][0]
		a = (Vector(self.rest[upper][2]) - Vector(self.rest[upper][1])).length
		b = (Vector(self.rest[lower][2]) - Vector(self.rest[lower][1])).length
		t = Vector(target)
		d = max(abs(a - b) + 1e-3, min(a + b - 1e-3, (t - s).length))
		n = (t - s).normalized()
		p = Vector(pole) - n * Vector(pole).dot(n)
		p.normalize()
		ca = (a * a + d * d - b * b) / (2.0 * a * d)
		e = s + n * (a * ca) + p * (a * math.sqrt(max(0.0, 1.0 - ca * ca)))
		self.aim(pose, upper, e - s, root)
		self.aim(pose, lower, s + n * d - e, root)
		return pose

	def apply(self, pose, root=(0, 0, 0)):
		for pb in self.arm.pose.bones:
			pb.rotation_mode = 'QUATERNION'
			r = pose.get(pb.name)
			if r is None:
				pb.rotation_quaternion = Quaternion()
			else:
				q_arm = Euler([math.radians(v) for v in r], 'XYZ').to_quaternion()
				rq = pb.bone.matrix_local.to_quaternion()
				pb.rotation_quaternion = rq.inverted() @ q_arm @ rq
			if pb.name == "root":
				pb.location = pb.bone.matrix_local.to_3x3().inverted() @ Vector(root)

	def world(self, local):
		return self.arm.matrix_world @ Vector(local)

	def to_local(self, world):
		return self.arm.matrix_world.inverted() @ Vector(world)


def blend_pose(a, b, t):
	out = {}
	for k in set(a) | set(b):
		qa = Euler([math.radians(v) for v in a.get(k, (0, 0, 0))], 'XYZ').to_quaternion()
		qb = Euler([math.radians(v) for v in b.get(k, (0, 0, 0))], 'XYZ').to_quaternion()
		e = qa.slerp(qb, t).to_euler('XYZ')
		out[k] = (math.degrees(e.x), math.degrees(e.y), math.degrees(e.z))
	return out


def track(keys, f, lag=0.0):
	# keys: [(frame, pose, root)]; eased in and out between keys. lag delays this part behind the body (frames).
	f = f - lag
	if f <= keys[0][0]:
		return keys[0][1], Vector(keys[0][2])
	for (fa, pa, ra), (fb, pb, rb) in zip(keys, keys[1:]):
		if f <= fb:
			t = smoother(fa, fb, f)
			return blend_pose(pa, pb, t), lerpv(ra, rb, t)
	return keys[-1][1], Vector(keys[-1][2])


def layered(keys, f, lags):
	# The body follows its keys; the parts named in lags (head, hands, tail of the scarf) arrive a little later,
	# which is most of what makes a move read as weight rather than as a puppet.
	pose, root = track(keys, f)
	for bone, lag in lags.items():
		p, _ = track(keys, f, lag)
		if bone in p:
			pose[bone] = p[bone]
	return pose, root


# ---- the scene --------------------------------------------------------------------------------------------------

class Opening:
	def __init__(self, scale_pct, samples):
		core.reset()
		scene = bpy.context.scene
		self.scene = scene
		scene.render.fps = FPS
		self.setup_render(scale_pct, samples)
		self.build_world()
		self.build_ground()
		self.build_village()
		self.build_people()
		self.mist = Mist()
		self.build_spores()
		self.build_lights()
		cam_data = bpy.data.cameras.new("cine_cam")
		self.cam = core.link(bpy.data.objects.new("cine_cam", cam_data))
		scene.camera = self.cam
		cam_data.sensor_fit = 'HORIZONTAL'
		cam_data.sensor_width = 36.0
		cam_data.clip_start = 0.05
		cam_data.clip_end = 600.0
		cam_data.dof.use_dof = True

	# -- render settings
	def setup_render(self, scale_pct, samples):
		s = self.scene
		s.render.engine = 'BLENDER_EEVEE'
		s.render.resolution_x = 1920
		s.render.resolution_y = 816
		s.render.resolution_percentage = scale_pct
		s.render.film_transparent = False
		s.render.image_settings.file_format = 'PNG'
		s.render.image_settings.color_depth = '16'
		s.render.image_settings.color_mode = 'RGB'
		ee = s.eevee
		for attr, val in (("taa_render_samples", samples), ("use_raytracing", True), ("use_shadows", True),
						  ("shadow_ray_count", 2), ("shadow_step_count", 8), ("volumetric_tile_size", '2'),
						  ("volumetric_samples", 48), ("volumetric_start", 0.1), ("volumetric_end", 220.0),
						  ("use_volumetric_shadows", True), ("volumetric_shadow_samples", 16), ("use_gtao", True),
						  ("gtao_distance", 0.6), ("fast_gi_method", 'GLOBAL_ILLUMINATION'), ("use_fast_gi", True)):
			try:
				setattr(ee, attr, val)
			except (AttributeError, TypeError):
				pass
		try:
			ee.ray_tracing_options.resolution_scale = '1'
		except (AttributeError, TypeError):
			pass
		vs = s.view_settings
		vs.view_transform = 'AgX'
		for look in ("AgX - Medium High Contrast", "Medium High Contrast", "AgX - Base Contrast", "None"):
			try:
				vs.look = look
				break
			except TypeError:
				continue
		vs.exposure = 0.0
		s.render.filter_size = 1.2

	# -- sky: dawn colours by direction, and a thin haze through all of it
	def build_world(self):
		w = self.scene.world
		w.use_nodes = True
		nt = w.node_tree
		for n in list(nt.nodes):
			nt.nodes.remove(n)
		N, L = nt.nodes.new, nt.links.new
		out = N("ShaderNodeOutputWorld")
		bg = N("ShaderNodeBackground")
		tc = N("ShaderNodeTexCoord")
		sep = N("ShaderNodeSeparateXYZ")
		L(tc.outputs["Generated"], sep.inputs[0])
		# Toward the sunrise (east, +X) the horizon warms.
		east = N("ShaderNodeMapRange")
		L(sep.outputs["X"], east.inputs[0])
		east.inputs[1].default_value = -0.4
		east.inputs[2].default_value = 1.0
		ramp = N("ShaderNodeValToRGB")
		cr = ramp.color_ramp
		cr.elements[0].position = 0.0
		cr.elements[0].color = (0.30, 0.22, 0.30, 1)
		cr.elements[1].position = 0.12
		cr.elements[1].color = (0.36, 0.30, 0.44, 1)
		e = cr.elements.new(0.45)
		e.color = (0.13, 0.13, 0.26, 1)
		e = cr.elements.new(1.0)
		e.color = (0.05, 0.06, 0.15, 1)
		L(sep.outputs["Z"], ramp.inputs["Fac"])
		warm = N("ShaderNodeMix")
		warm.data_type = 'RGBA'
		warm.blend_type = 'ADD'
		hz = N("ShaderNodeMapRange")
		L(sep.outputs["Z"], hz.inputs[0])
		hz.inputs[1].default_value = 0.25
		hz.inputs[2].default_value = 0.0
		mul = N("ShaderNodeMath")
		mul.operation = 'MULTIPLY'
		L(hz.outputs[0], mul.inputs[0])
		L(east.outputs[0], mul.inputs[1])
		self.sky_warm = mul
		L(mul.outputs[0], warm.inputs[0])
		L(ramp.outputs["Color"], warm.inputs[6])
		warm.inputs[7].default_value = (0.75, 0.42, 0.30, 1)
		L(warm.outputs[2], bg.inputs["Color"])
		bg.inputs["Strength"].default_value = 1.0
		self.sky = bg
		L(bg.outputs[0], out.inputs["Surface"])
		# Haze in a big box round the valley: a world volume in EEVEE would swallow the sky and the sun.
		hm, hnt, hout = node_mat("cine_haze")
		vol = hnt.nodes.new("ShaderNodeVolumePrincipled")
		vol.inputs["Color"].default_value = (0.74, 0.72, 0.84, 1)
		vol.inputs["Density"].default_value = 0.003
		vol.inputs["Anisotropy"].default_value = 0.55
		hnt.links.new(vol.outputs[0], hout.inputs["Volume"])
		self.haze = vol
		bpy.ops.mesh.primitive_cube_add(size=1.0)
		box = bpy.context.active_object
		box.name = "cine_haze"
		box.location = (0.0, 20.0, 30.0)
		box.scale = (320.0, 320.0, 64.0)
		box.data.materials.append(hm)

	# -- ground, with the pond's basin and the back hill
	def build_ground(self):
		size, n = 170.0, 340
		xs = np.linspace(-size * 0.5, size * 0.5, n + 1) - 2.0
		ys = np.linspace(-size * 0.5, size * 0.5, n + 1) + 18.0
		verts = []
		mud = []
		wet = []
		for y in ys:
			for x in xs:
				h = ground_height(x, y)
				verts.append((x, y, h))
				q = pond_q(x, y)
				mud.append(smooth(1.12, 0.98, q))
				wet.append(smooth(WATER_Z + 0.22, WATER_Z + 0.02, h) if q < 1.0 else 0.0)
		faces = []
		w = n + 1
		for j in range(n):
			for i in range(n):
				a = j * w + i
				faces.append((a, a + 1, a + w + 1, a + w))
		me = bpy.data.meshes.new("cine_ground")
		me.from_pydata(verts, [], faces)
		for name, vals in (("mud", mud), ("wet", wet)):
			at = me.attributes.new(name, 'FLOAT', 'POINT')
			at.data.foreach_set("value", np.array(vals, dtype=np.float32))
		me.shade_smooth()
		ob = core.link(bpy.data.objects.new("cine_ground", me))
		ob.data.materials.append(ground_material())
		self.ground = ob

		# Water: a fine sheet clipped to the pond, rippled by a wave modifier where the bucket goes in.
		wm = bpy.data.meshes.new("cine_water")
		wv, wf, idx = [], [], {}
		step = 0.12
		half = 12.5
		k = int(half * 2 / step)
		for j in range(k + 1):
			for i in range(k + 1):
				u = -half + i * step
				v = -half + j * step
				c, s = math.cos(POND_YAW), math.sin(POND_YAW)
				x = POND_C.x + u * c - v * s
				y = POND_C.y + u * s + v * c
				if pond_q(x, y) < 0.97:
					idx[(i, j)] = len(wv)
					wv.append((x, y, WATER_Z))
		for j in range(k):
			for i in range(k):
				q = [idx.get((i, j)), idx.get((i + 1, j)), idx.get((i + 1, j + 1)), idx.get((i, j + 1))]
				if None not in q:
					wf.append(q)
		wm.from_pydata(wv, [], wf)
		wm.shade_smooth()
		self.water = core.link(bpy.data.objects.new("cine_water", wm))
		self.water.data.materials.append(water_material())
		self.ripple_at = core.link(bpy.data.objects.new("cine_ripple", None))
		self.wave = self.water.modifiers.new("ripple", 'WAVE')
		self.wave.use_normal = False
		self.wave.start_position_object = self.ripple_at
		self.wave.height = 0.010
		self.wave.width = 0.22
		self.wave.narrowness = 1.4
		self.wave.speed = 0.035
		self.wave.time_offset = 118.0
		self.wave.lifetime = 0.0
		self.wave.damping_time = 70.0
		self.wave.falloff_radius = 3.2

		# Grass: blades scattered over the dry land, away from the mud, the houses and the yard.
		rnd = random.Random(7)
		bv, bf, tip, tone = [], [], [], []
		count = 0
		blocked = [(G(-2, -10), 4.2, 3.6), (G(9.5, -7), 3.2, 3.0), (G(-10.5, 3), 3.0, 2.8), (G(9, 8.5), 3.0, 3.0),
				   (G(-7, 16.5), 2.8, 2.7), (G(13.5, -13), 1.9, 1.8), (G(-3.7, -2.2), 1.9, 2.6), (G(2.5, -2), 1.2, 1.2),
				   (G(-1.0, -5.0), 2.2, 1.8)]
		while count < 150000:
			x = rnd.uniform(-46.0, 32.0)
			y = rnd.uniform(-26.0, 46.0) if count < 100000 else rnd.uniform(26.0, 66.0)
			q = pond_q(x, y)
			if q < 1.16:
				continue
			if any(abs(x - c.x) < hx and abs(y - c.y) < hy for c, hx, hy in blocked):
				continue
			# The yard path from the door to the well is bare.
			if abs(x - (-1.2)) < 1.3 and -4.0 < y < 7.0:
				continue
			z = ground_height(x, y)
			hgt = rnd.uniform(0.10, 0.30) * (1.0 + 0.6 * smooth(1.6, 1.16, q))
			a = rnd.uniform(0, math.tau)
			lean = rnd.uniform(0.02, 0.09)
			wdt = rnd.uniform(0.012, 0.022)
			ca, sa = math.cos(a), math.sin(a)
			b = len(bv)
			bv += [(x - ca * wdt, y - sa * wdt, z - 0.01), (x + ca * wdt, y + sa * wdt, z - 0.01),
				   (x + lean * -sa, y + lean * ca, z + hgt)]
			bf.append((b, b + 1, b + 2))
			d = 1.0 if rnd.random() < 0.18 else 0.0
			tip += [0.0, 0.0, 1.0]
			tone += [d, d, d]
			count += 1
		gm = bpy.data.meshes.new("cine_grass")
		gm.from_pydata(bv, [], bf)
		for name, vals in (("tip", tip), ("tone", tone)):
			at = gm.attributes.new(name, 'FLOAT', 'POINT')
			at.data.foreach_set("value", np.array(vals, dtype=np.float32))
		go = core.link(bpy.data.objects.new("cine_grass", gm))
		go.data.materials.append(grass_material())

	# -- grandmother's village, from GameVillage.cpp BuildVillage
	def build_village(self):
		Z = lambda p: Vector((p.x, p.y, ground_height(p.x, p.y)))
		for (x, z, w, h, d, yaw, model) in ((-2.0, -10.0, 7.0, 3.6, 6.0, 0.0, "house_a"), (9.5, -7.0, 5.5, 3.2, 5.0, 0.12, "house_b"),
											(-10.5, 3.0, 5.0, 3.0, 4.6, -0.15, "house_a"), (9.0, 8.5, 5.0, 3.1, 5.0, 0.05, "house_b"),
											(-7.0, 16.5, 4.6, 2.9, 4.4, 0.20, "house_a")):
			place(model, Z(G(x, z)), yaw, (w, h, d))
		place("well", Z(G(2.5, -2.0)))
		place("shed", Z(G(13.5, -13.0)), 0.0, (3.0, 2.4, 2.8))
		for (x, z, s) in ((-6.5, -17, 1.15), (6.5, -15.5, 0.95), (15, -2, 1.2), (-13.5, 10, 1.05), (14, 18, 1.1),
						  (17, 9, 1.0), (-8, 22, 1.15), (11, 24, 0.95)):
			place("tree", Z(G(x, z)), x * 0.7, (s, s, s))
		pines = [(-4.5, -26, 1.1), (11, -25.5, 1.2), (4.5, -27.5, 0.95)]
		# The hill behind carries more of them up to the ridge.
		r = random.Random(11)
		for i in range(70):
			x = r.uniform(-45, 35)
			y = r.uniform(30, 64)
			pines.append((x, -y, r.uniform(0.9, 1.5)))
		for (x, z, s) in pines:
			place("pine", Z(G(x, z)), r.uniform(0, 6.28), (s, s, s))
		place("rock", Z(G(9.8, -22.4)), 0.6)
		place("rock", Z(G(-3.6, -21.6)), 2.1, (0.8, 0.8, 0.8))
		for row in range(3):
			place("garden_bed", Z(G(-3.7, -3.8 + 1.6 * row)), 0.0, (3.2, 1.0, 0.9))
		for a, b in (((-6.0, -5.5), (-6.0, 1.5)), ((-6.0, 1.5), (-1.0, 1.5)), ((12.5, 4.0), (12.5, 12.0))):
			A, B = G(*a), G(*b)
			length = (B - A).length
			posts = int(length / 1.5) + 1
			for i in range(posts + 1):
				place("fence_post", Z(A.lerp(B, i / posts)))
			span = length / posts
			yaw = math.atan2(b[0] - a[0], b[1] - a[1])
			for i in range(posts):
				mid = A.lerp(B, (i + 0.5) / posts)
				place("fence_rail", Vector((mid.x, mid.y, ground_height(mid.x, mid.y) + 0.62)), yaw, (0.08, 0.12, span))
		place("truck", Z(G(11.5, 15.0)), 0.30)
		place("jangdok", Z(G(3.4, -11.4)))
		self.bench = place("pyeongsang", Z(G(4.3, -6.9)), 0.2)
		place("tiller", Z(G(10.4, -12.2)), 0.6)
		place("gate", Z(G(9.5, -2.4)), 0.12)
		place("greenhouse", Z(G(17.6, -8.2)))
		place("jangdok", Z(G(-10.8, 19.4)), 1.1, (0.85, 0.85, 0.85))
		# Reeds round the old shore and stones on the bared mud.
		r = random.Random(5)
		for i in range(64):
			th = r.uniform(0, math.tau)
			p = POND_C + Vector((math.cos(th), math.sin(th), 0.0)) * 30.0
			# March in from far out to the old shore, then a little either side of it.
			d = (p - POND_C).normalized()
			edge = shore_point(d, -0.02)
			if (edge - G(-2, -10)).length < 7.5:
				continue
			# Clear of where grandmother goes down to the water, and of the camera beside her.
			if (edge - self.shore()[1]).length < 4.5:
				continue
			pt = edge + d * r.uniform(-0.6, 1.4)
			s = r.uniform(0.8, 1.3)
			place("reeds", Vector((pt.x, pt.y, ground_height(pt.x, pt.y))), r.uniform(0, 6.28), (s, s, s))
		for i in range(14):
			th = r.uniform(0, math.tau)
			d = Vector((math.cos(th), math.sin(th), 0.0))
			pt = shore_point(d, -0.12)
			s = r.uniform(0.25, 0.5)
			place("rock", Vector((pt.x, pt.y, ground_height(pt.x, pt.y) - 0.04)), r.uniform(0, 6.28), (s, s, s))

	# -- grandmother, Hayul and the neighbour asleep on the bench
	def build_people(self):
		gm = importlib.import_module("assets.grandma")
		shown, arm, res = asset("grandma")
		self.gma = Body(gm, arm)
		self.gma_mod = gm
		self.gma_objs = shown

		pm = importlib.import_module("assets.player")
		shown, arm, res = asset("player")
		self.hayul = Body(pm, arm)
		# At home she is not dressed for the road: the pack, bedroll and cup stay indoors.
		for o in shown:
			vg = o.vertex_groups.get("pack")
			if vg is None:
				continue
			me = o.data
			drop = set()
			gi = vg.index
			for v in me.vertices:
				for g in v.groups:
					if g.group == gi and g.weight > 0.5:
						drop.add(v.index)
			import bmesh
			bm = bmesh.new()
			bm.from_mesh(me)
			bm.verts.ensure_lookup_table()
			bmesh.ops.delete(bm, geom=[bm.verts[i] for i in drop], context='VERTS')
			bm.to_mesh(me)
			bm.free()

		shown, arm, res = asset("sleeper")
		self.sleeper_arm = arm
		self.sleeper_objs = shown
		self.sleeper_clip = (res.get("clips") or [None])[0]

		# The bucket, made the way the well's bucket is made.
		bucket_m = mat.make("bucket_wood", (0.40, 0.31, 0.22), pattern="wood", rough=0.85, bump=0.4)
		metal = mat.get("metal")
		water = mat.make("well_water", (0.04, 0.07, 0.08), pattern="plain", rough=0.06, grime=0.0, edge=0.0, bump=0.02)
		parts = [geo.lathe([(0.0, 0.0), (0.12, 0.0), (0.13, 0.02), (0.16, 0.26), (0.145, 0.26), (0.115, 0.03), (0.0, 0.03)],
						   (0, 0, -0.34), mat=bucket_m, segments=16, name="bucket")]
		for hz in (0.06, 0.2):
			rr = 0.125 + 0.03 * hz / 0.26
			parts.append(geo.cylinder(rr + 0.01, 0.025, (0, 0, -0.34 + hz), mat=metal, segments=16, name="hoop", caps=False))
		arc = [(math.cos(a) * 0.15, 0, -0.34 + 0.25 + math.sin(a) * 0.09) for a in [math.pi * t / 8 for t in range(9)]]
		parts.append(geo.tube(arc, 0.008, mat=metal, segments=5, name="bucket_handle"))
		self.bucket_fill = geo.cylinder(0.145, 0.01, (0, 0, -0.34 + 0.20), mat=water, segments=16, name="bucket_water")
		self.bucket = geo.join(parts, "cine_bucket")
		self.bucket_fill.parent = self.bucket
		self.bucket_fill.matrix_parent_inverse = Matrix.Identity(4)
		# The handle's top is the origin: hand-held, it hangs from there.

		# The stain on the back of her left hand, which grows when the spore lands.
		self.stain_m, self.stain_e = glow_material("cine_stain", SPORE, 0.0)
		self.stain = geo.sphere((0.03, 0.022, 0.006), (0, 0, 0), mat=None, segments=12, rings=8, name="cine_stain")
		self.stain.data.materials.append(self.stain_m)
		self.stain.parent = self.gma.arm
		self.stain.parent_type = 'BONE'
		self.stain.parent_bone = "hand_L"

	# -- spores: the drift over the village, the river over the ridge, those settled on roofs, and three heroes
	def build_spores(self):
		self.drift = Spores("cine_drift", 9000, (0.010, 0.026), 7.0, 1)
		r = self.drift.rnd
		self.drift_base = np.stack([r.uniform(-40, 30, 9000), r.uniform(-25, 50, 9000), r.uniform(0.2, 9.0, 9000)], 1)
		self.drift_rank = r.random(9000)
		self.drift_phase = r.uniform(0, 100, 9000)
		# Each one is carried in on the wind from over the ridge: the moment (film seconds) it passes its place over
		# the village. The air fills as the story asks (a few at first, more from S3, most from S4), but every spore
		# arrives by travelling, none appears where it is.
		fs = np.arange(-400.0, 361.0)
		amount = 0.012 + 0.10 * np_smooth(150, 230, fs) + 0.88 * np_smooth(250, 345, fs)
		self.drift_arrive = film_seconds(np.interp(self.drift_rank, amount, fs))
		early = self.drift_rank < 0.012
		self.drift_arrive[early] = r.uniform(-30.0, timing.FILM_LAST / FPS, int(early.sum()))
		# The wind that carries them: a steady breeze off the ridge, easing as the spores settle over the village (S4b-S5).
		# Its run (metres travelled since a fixed time) tells how far upwind each one still is.
		grid = np.arange(-120.0, timing.FILM_LAST / FPS + 2.0, 0.02)
		speed = 3.0 - 1.8 * np_smooth(timing.film(263) / FPS, timing.film(305) / FPS, grid)
		self.wind_grid = grid
		self.wind_run = np.cumsum(speed) * 0.02
		self.drift_run_at = np.interp(self.drift_arrive, grid, self.wind_run)

		nr = 30000
		self.river = Spores("cine_river", nr, (0.03, 0.07), 9.0, 2)
		r = self.river.rnd
		self.river_u = r.random(nr)
		self.river_lat = r.normal(0, 1, nr)
		self.river_up = r.normal(0, 1, nr)
		self.river_phase = r.uniform(0, 100, nr)
		# The river: each spore sets off over the ridge at its own moment and pours down the hill in 7-10 s of film.
		# More set off early, so a front runs ahead and the stream thickens behind it.
		t0 = timing.film(196) / FPS
		t1 = timing.FILM_LAST / FPS
		self.river_birth = t0 + (t1 - t0) * self.river_u ** 1.6
		self.river_speed = 1.0 / r.uniform(7.0, 10.0, nr)

		# Where spores come to rest on roofs and jars: cast down onto whatever is there.
		bpy.context.view_layer.update()
		dg = bpy.context.evaluated_depsgraph_get()
		rest = []
		rr = random.Random(3)
		boxes = [(G(-2, -10), 4.2, 3.6), (G(9.5, -7), 3.2, 3.0), (G(-10.5, 3), 3.0, 2.8), (G(9, 8.5), 3.0, 3.0), (G(-7, 16.5), 2.8, 2.7),
				 (G(13.5, -13), 1.9, 1.8), (G(3.4, -11.4), 1.0, 0.8), (G(4.3, -6.9), 1.1, 1.0), (G(2.5, -2), 1.3, 1.3)]
		for c, hx, hy in boxes:
			for i in range(500):
				o = Vector((c.x + rr.uniform(-hx, hx), c.y + rr.uniform(-hy, hy), 30.0))
				hit, loc, nor, ix, ob, mx = self.scene.ray_cast(dg, o, Vector((0, 0, -1)))
				if hit and loc.z > 0.25 and nor.z > 0.25:
					rest.append((loc.x, loc.y, loc.z + 0.01))
		self.settled = Spores("cine_settled", len(rest), (0.008, 0.02), 6.0, 3)
		self.settled_pos = np.array(rest, dtype=np.float32)
		self.settled_rank = self.settled.rnd.random(len(rest))
		# When each comes down to rest (film seconds); it falls in from above and upwind for two seconds before that.
		fs = np.arange(1.0, 361.0)
		self.settled_land = film_seconds(np.interp(self.settled_rank, np_smooth(250, 355, fs), fs))
		self.settled_phase = self.settled.rnd.uniform(0, 100, len(rest))

		self.heroes = []
		for i in range(3):
			m, e = glow_material("cine_hero_%d" % i, SPORE, 40.0)
			ob = geo.sphere((1, 1, 1), (0, 0, 0), segments=12, rings=8, name="cine_hero_%d" % i)
			ob.data.materials.append(m)
			ld = bpy.data.lights.new("cine_hero_light_%d" % i, 'POINT')
			ld.color = SPORE[:3]
			ld.energy = 0.0
			ld.shadow_soft_size = 0.02
			lo = core.link(bpy.data.objects.new("cine_hero_light_%d" % i, ld))
			self.heroes.append((ob, e, lo))

	def build_lights(self):
		sd = bpy.data.lights.new("cine_sun", 'SUN')
		sd.color = (1.0, 0.70, 0.52)
		sd.angle = math.radians(1.2)
		self.sun = core.link(bpy.data.objects.new("cine_sun", sd))
		# Window glow of grandmother's house and a soft cold fill from the sky side.
		wl = bpy.data.lights.new("cine_window", 'AREA')
		wl.color = (1.0, 0.66, 0.34)
		wl.energy = 60.0
		wl.size = 1.2
		self.window = core.link(bpy.data.objects.new("cine_window", wl))
		self.window.location = G(-2.0, -6.9, 1.4)
		self.window.rotation_euler = (math.radians(90), 0, 0)
		fl = bpy.data.lights.new("cine_spore_fill", 'AREA')
		fl.color = SPORE[:3]
		fl.energy = 0.0
		fl.size = 40.0
		self.fill = core.link(bpy.data.objects.new("cine_spore_fill", fl))
		self.fill.location = (0.0, 40.0, 25.0)
		self.fill.rotation_euler = (math.radians(-60), 0, 0)

	# ---- per-frame state ----------------------------------------------------------------------------------------

	def set_sun(self, elevation, azimuth, energy):
		el, az = math.radians(elevation), math.radians(azimuth)
		d = Vector((math.cos(el) * math.cos(az), math.cos(el) * math.sin(az), math.sin(el)))
		self.sun.rotation_euler = (-d).to_track_quat('-Z', 'Y').to_euler()
		self.sun.data.energy = energy

	def look(self, pos, target, lens, focus=None, fstop=4.0, roll=0.0):
		self.cam.location = pos
		d = Vector(target) - Vector(pos)
		q = d.to_track_quat('-Z', 'Y')
		if roll:
			q = q @ Quaternion((0, 0, 1), math.radians(roll))
		self.cam.rotation_euler = q.to_euler()
		self.cam.data.lens = lens
		self.cam.data.dof.focus_distance = (Vector(focus) - Vector(pos)).length if focus is not None else d.length
		self.cam.data.dof.aperture_fstop = fstop

	def frame(self, film):
		# Everything below is written in story frames; the film holds each shot longer (timing.py).
		self.scene.frame_set(film)
		self.film_f = film
		f = timing.story(film)
		t = f / FPS
		sh = self.shots
		# Dawn brightens across the 15 s; the sun clears the hill to the east.
		self.set_sun(lerp(9.0, 17.0, smooth(1, 360, f)), lerp(-14.0, -6.0, smooth(1, 360, f)), lerp(3.2, 5.0, smooth(1, 360, f)))
		self.sky.inputs["Strength"].default_value = lerp(1.5, 2.2, smooth(1, 360, f))
		self.haze.inputs["Density"].default_value = lerp(0.0035, 0.0022, smooth(1, 300, f)) + 0.0015 * smooth(300, 360, f)
		self.haze.inputs["Color"].default_value = tuple(lerp(a, b, smooth(220, 360, f)) for a, b in zip((0.74, 0.72, 0.84), (0.62, 0.95, 0.86))) + (1,)
		self.window.data.energy = lerp(60.0, 15.0, smooth(1, 200, f))
		self.fill.data.energy = 9000.0 * smooth(230, 350, f)
		# The mist thins as the drought takes it: the upper two layers tear first.
		thin = smooth(10, 70, f)
		self.mist.set(f, (lerp(1.0, 0.75, thin), lerp(0.9, 0.35, thin), lerp(0.7, 0.12, thin)), lerp(2.2, 1.4, thin) * (1.0 - 0.45 * smooth(230, 320, f)))
		self.pose_grandma(f)
		self.pose_hayul(f)
		self.pose_sleeper(f)
		self.move_spores(f, t)
		[shot for shot in sh if shot[0] <= f][-1][2](f)

	# grandmother: out of the house with the bucket, down onto the mud, the dip, the spore, the yawn
	def shore(self):
		if not hasattr(self, "_shore"):
			d = Vector((0.80, -0.60, 0.0)).normalized()
			water = shore_point(d, WATER_Z)
			kneel = water + d * 0.30
			start = shore_point(d, -0.01) + d * 0.6
			self._shore = (d, water, kneel, start)
		return self._shore

	def place_body(self, body, xy, facing):
		p = Vector((xy.x, xy.y, ground_height(xy.x, xy.y)))
		body.arm.location = p
		# The rigs face -Y; turn that toward the facing direction.
		body.arm.rotation_euler = (0.0, 0.0, math.atan2(facing.y, facing.x) + math.pi * 0.5)
		bpy.context.view_layer.update()

	def pose_grandma(self, f):
		gm, B = self.gma_mod, self.gma
		d, water, kneel, start = self.shore()
		toward = -d
		# Her path: out in front of the porch, round the house's corner (never through it) to the bank (S1),
		# then two short steps onto the mud (S2).
		bank = start
		if f < 73:
			path = [G(-3.2, -6.1), G(-6.6, -6.0), bank]
			k = smooth(10, 110, f)
			xy = along(path, k)
			ahead = along(path, min(1.0, k + 0.05)) - along(path, max(0.0, k - 0.05))
			facing = ahead.normalized() if ahead.length > 1e-4 else (path[1] - path[0]).normalized()
			walking = f >= 10
		elif f < 96:
			k = smooth(73, 96, f)
			xy = bank.lerp(kneel, k)
			facing = toward
			walking = True
		else:
			xy = kneel
			facing = toward
			walking = False
		self.place_body(B, xy, facing)

		def walk(ph, bucket=True):
			# A short, careful old step: small swing, knees soft, the body bobbing a little over each foot.
			s = math.sin(ph)
			c = math.cos(ph)
			pose = {"spine": (14, 0, 2 * s), "chest": (10, 0, -3 * s), "neck": (-10, 0, 0), "head": (-12 + 2 * abs(c), 0, -2 * s),
					"thigh_L": (-16 * s - 4, 0, 0), "shin_L": (8 + 22 * max(0.0, -c * s * 2), 0, 0),
					"thigh_R": (16 * s - 4, 0, 0), "shin_R": (8 + 22 * max(0.0, c * s * 2), 0, 0)}
			B.level(pose, "foot_L")
			B.level(pose, "foot_R")
			gm.hands_behind(pose, sides=("L",))
			if bucket:
				B.reach(pose, "upperarm_R", "forearm_R", (-0.25, -0.10, 0.62), (-0.4, 0.3, -1.0))
			return pose, (0, 0, -0.018 + 0.012 * abs(c))

		stand, _ = walk(0.0)
		squat, sroot = gm.squat_pose(0.0)
		# Down on her heels, reaching the bucket into the water before her.
		dip = dict(squat)
		dip["spine"] = (48, 0, 0)
		dip["chest"] = (26, 0, 0)
		dip["head"] = (-6, 0, 0)
		into = Vector((water.x, water.y, WATER_Z + 0.27)) + d * 0.02
		self._into = into
		tgt_local = B.to_local(into)
		B.reach(dip, "upperarm_R", "forearm_R", tgt_local - Vector(sroot) * 0.0, (-0.3, -0.2, -1.0), sroot)
		B.aim(dip, "hand_R", (0.0, -0.5, -1.0), sroot)
		lift = dict(squat)
		lift["spine"] = (28, 0, 0)
		B.reach(lift, "upperarm_R", "forearm_R", (-0.24, -0.25, 0.40), (-0.3, 0.0, -1.0), sroot)
		# Set down beside her, then up with both hands on her back: the sore back of a long life of this.
		setdown = dict(squat)
		setdown["spine"] = (30, 0, 8)
		B.reach(setdown, "upperarm_R", "forearm_R", (-0.36, -0.12, 0.30), (-0.3, 0.0, -1.0), sroot)
		backhands = {"spine": (-4, 0, 0), "chest": (-8, 0, 0), "neck": (-2, 0, 0), "head": (-10, 0, 0)}
		gm.hands_behind(backhands, lift=0.04)
		breathe = {"spine": (2, 0, 0), "chest": (3, 0, 0), "neck": (-2, 0, 0), "head": (-4, 0, 0)}
		gm.hands_behind(breathe)
		# S3b: the hand comes round, the other tugs the sleeve over the stain, then the yawn.
		look = {"spine": (6, 0, 0), "chest": (8, 0, 0), "neck": (8, 0, 0), "head": (14, 0, 6)}
		B.reach(look, "upperarm_L", "forearm_L", (0.05, -0.30, 0.86), (0.6, 0.2, -1.0))
		B.aim(look, "hand_L", (-0.3, -0.6, 0.3))
		wrist = B.tip(look, "forearm_L")
		B.reach(look, "upperarm_R", "forearm_R", wrist + Vector((-0.10, -0.06, 0.06)), (-0.6, 0.2, -1.0))
		tug = dict(look)
		B.reach(tug, "upperarm_R", "forearm_R", wrist + Vector((0.02, -0.05, 0.02)), (-0.6, 0.2, -1.0))
		tug["head"] = (6, 0, 2)
		yawn = {"spine": (-3, 0, 0), "chest": (-7, 0, 0), "neck": (-4, 0, 0), "head": (-16, 0, 4)}
		gm.hands_behind(yawn, sides=("L",))
		gm.hand_at_mouth(yawn)
		upward = {"spine": (-2, 0, 0), "chest": (-6, 0, 0), "neck": (-14, 0, 0), "head": (-26, 0, -6)}
		gm.hands_behind(upward)

		if f < 96:
			ph = (f - 10) * (math.tau / 20.0) if walking else 0.0
			pose, root = walk(ph)
			if f >= 88:
				pose = blend_pose(pose, stand, smooth(88, 96, f))
			B.apply(pose, root)
		else:
			keys = [(96, stand, (0, 0, 0)), (108, squat, sroot), (116, dip, sroot), (126, dip, sroot), (132, lift, sroot),
					(138, setdown, sroot), (146, backhands, (0, 0, 0.0)), (160, breathe, (0, 0, 0)), (186, breathe, (0, 0, 0)),
					(196, look, (0, 0, 0)), (204, tug, (0, 0, 0)), (210, yawn, (0, 0, 0)), (232, yawn, (0, 0, 0)),
					(256, upward, (0, 0, 0)), (360, upward, (0, 0, 0))]
			pose, root = layered(keys, f, {"head": 2.5, "neck": 1.5, "hand_L": 2.0, "hand_R": 2.0, "forearm_R": 1.0})
			# A breath under everything once she is still.
			br = math.sin(self.film_f * math.tau / 90.0)
			ch = pose.get("chest", (0, 0, 0))
			pose["chest"] = (ch[0] - 1.5 * br, ch[1], ch[2])
			B.apply(pose, root)
		bpy.context.view_layer.update()

		# The bucket: in her right hand until she sets it down at 138.
		hand = B.arm.pose.bones["hand_R"]
		hw = B.arm.matrix_world @ hand.tail
		if f < 136:
			self.bucket.location = hw + Vector((0, 0, -0.02))
			tilt = 0.0
			if 112 <= f <= 130:
				dipk = smooth(110, 117, f) * (1.0 - smooth(124, 131, f))
				tilt = math.radians(62) * dipk
				# Into the water at arm's end: the rim goes under, the bucket drinks.
				into = self._into
				self.bucket.location = self.bucket.location.lerp(into, dipk)
			yaw = math.atan2(d.y, d.x)
			self.bucket.rotation_euler = Euler((0.0, tilt, yaw), 'XYZ')
			self._bucket_rest = None
		else:
			if getattr(self, "_bucket_rest", None) is None:
				p = Vector(self.bucket.location)
				self._bucket_rest = Vector((p.x, p.y, ground_height(p.x, p.y) + 0.34))
			self.bucket.location = self._bucket_rest
			self.bucket.rotation_euler = (0, 0, 0.4)
		self.bucket_fill.hide_render = f < 124
		self.ripple_at.location = water + d * 0.1

		# The stain glows and spreads from the landing at 170, and dims under the sleeve.
		land = 170
		grow = smooth(land, land + 18, f)
		bpy.context.view_layer.update()
		if f <= land or getattr(self, "_stain_set", False) is False:
			hb = B.arm.pose.bones["hand_L"]
			back = (B.arm.matrix_world.to_3x3() @ Vector((0, 1, 0))).normalized()
			p = B.arm.matrix_world @ hb.head.lerp(hb.tail, 0.55) + back * 0.028 + Vector((0, 0, 0.012))
			self.stain.matrix_world = Matrix.Translation(p) @ (B.arm.matrix_world.to_3x3() @ hb.matrix.to_3x3()).to_4x4()
			self._stain_set = f >= land
			self._stain_hero = p
		self.stain.scale = Vector((1, 1, 1)) * lerp(0.35, 1.1, grow)
		self.stain.hide_render = f < land - 1
		self.stain_e.inputs["Strength"].default_value = (0.3 + 3.0 * grow * (0.75 + 0.25 * math.sin(self.film_f * 0.3))) * (1.0 - 0.8 * smooth(200, 208, f))

	def pose_hayul(self, f):
		B = self.hayul
		spot = G(-0.6, -4.4)
		self.place_body(B, spot, Vector((0.2, -1.0, 0)))
		idle = {"chest": (2, 0, 0), "upperarm_L": (0, -3, 0), "upperarm_R": (0, 3, 0), "forearm_L": (-6, 0, 0), "forearm_R": (-6, 0, 0)}
		up = {"chest": (-6, 0, 0), "neck": (-14, 0, 0), "head": (-22, 0, 4), "upperarm_L": (0, -4, 0), "upperarm_R": (0, 4, 0),
			  "forearm_L": (-8, 0, 0), "forearm_R": (-8, 0, 0)}
		palm = dict(up)
		B.reach(palm, "upperarm_R", "forearm_R", (-0.20, -0.42, 1.30), (-0.5, 0.4, -1.0))
		B.aim(palm, "hand_R", (-0.25, -0.9, 0.12))
		palm["head"] = (-8, 0, 10)
		palm["neck"] = (6, 0, 0)
		smile = dict(palm)
		smile["head"] = (-4, 4, 16)
		smile["chest"] = (-2, 0, 4)
		keys = [(289, idle, (0, 0, 0)), (300, up, (0, 0, 0)), (312, up, (0, 0, 0)), (322, palm, (0, 0, 0)), (334, smile, (0, 0, -0.01)),
				(360, smile, (0, 0, -0.01))]
		pose, root = layered(keys, f, {"head": 3.0, "hand_R": 2.5, "scarf_tail": 5.0})
		br = math.sin(self.film_f * math.tau / 80.0)
		ch = pose.get("chest", (0, 0, 0))
		pose["chest"] = (ch[0] - 1.2 * br, ch[1], ch[2])
		B.apply(pose, root)
		bpy.context.view_layer.update()

	def pose_sleeper(self, f):
		arm = self.sleeper_arm
		if not hasattr(self, "_sleeper_placed"):
			# Asleep on the bench since last night.
			p = self.bench.matrix_world @ Vector((0, 0, 0.45))
			arm.location = p
			arm.rotation_euler = (0, 0, 0.2 + math.pi * 0.5)
			self._sleeper_placed = True
			clip = self.sleeper_clip
			if clip is not None:
				# The breathing clip, looped through the whole cinema on a strip of its own.
				ad = arm.animation_data or arm.animation_data_create()
				ad.action = None
				track = ad.nla_tracks.new()
				strip = track.strips.new("breathe", 0, clip["action"])
				strip.repeat = 40.0

	def move_spores(self, f, t):
		# The ambient drift: almost none at first, then the air fills from the ridge's side.
		# Motion runs on film seconds, so the wind keeps one speed whichever shot is held longer.
		tf = self.film_f / FPS
		r = self.drift
		b = self.drift_base
		ph = self.drift_phase
		wind = np.array([0.25, -0.966, -0.02], dtype=np.float32)
		ahead = float(np.interp(tf, self.wind_grid, self.wind_run)) - self.drift_run_at
		pos = b + wind[None, :] * ahead[:, None]
		pos[:, 0] += 0.35 * np.sin(tf * 0.5 + ph) + 0.15 * np.sin(tf * 1.3 + ph * 1.3)
		pos[:, 1] += 0.35 * np.sin(tf * 0.45 + ph * 0.7)
		pos[:, 2] += 0.25 * np.sin(tf * 0.6 + ph * 1.1)
		ground = np.array([ground_height(float(x), float(y)) for x, y in pos[:, :2]], dtype=np.float32)
		pos[:, 2] = np.maximum(pos[:, 2], ground + 0.3)
		# They come into being far upwind, beyond the ridge and the haze, and are seen only as they ride in.
		vis = np.clip((60.0 + ahead) / 6.0, 0.0, 1.0)
		twinkle = 0.75 + 0.25 * np.sin(tf * 2.0 + ph * 5.0)
		r.write(pos, r.base_size * vis * twinkle)

		# The river: over the ridge and down the hill toward the houses and the pond, its front advancing in S4.
		rv = self.river
		run = (tf - self.river_birth) * self.river_speed
		u = np.clip(run, 0.0, 0.999)
		path = np.array([[6.0, 92.0, 22.0], [2.0, 66.0, 18.5], [-2.0, 54.0, 15.5], [-4.0, 40.0, 8.0], [-6.0, 28.0, 3.2], [-8.0, 16.0, 1.6], [-12.0, 8.0, 1.0]], dtype=np.float32)
		n = len(path) - 1
		s = u * n
		i = np.minimum(s.astype(int), n - 1)
		k = (s - i)[:, None]
		k = k * k * (3 - 2 * k)
		center = path[i] * (1 - k) + path[i + 1] * k
		spread = 2.0 + 16.0 * u
		pos = center.copy()
		pos[:, 0] += self.river_lat * spread
		pos[:, 2] += np.abs(self.river_up) * (0.5 + 2.6 * u) + 0.4 * np.sin(tf * 0.9 + self.river_phase)
		pos[:, 1] += 0.8 * np.sin(tf * 0.55 + self.river_phase * 1.7)
		# Keep them over the hill, not inside it.
		hill = np.array([ground_height(float(x), float(y)) for x, y in pos[:, :2]], dtype=np.float32)
		pos[:, 2] = np.maximum(pos[:, 2], hill + 0.15)
		# Seen from the moment they top the ridge until they thin out among the houses.
		vis = np.clip(run * 14.0, 0.0, 1.0) * np.clip((1.0 - run) * 6.0, 0.0, 1.0) * (run > 0)
		rv.write(pos, rv.base_size * vis * (0.8 + 0.2 * np.sin(tf * 1.8 + self.river_phase * 3.0)))

		# Settled on roofs and jars, more and more from S4 on: each drifts down from above and upwind and comes to rest.
		st = self.settled
		fall = np.clip((tf - (self.settled_land - 2.2)) / 2.2, 0.0, 1.0)
		ease = 1.0 - (1.0 - fall) ** 2
		sp = self.settled_phase
		drop = np.array([-0.45, 1.5, 2.0], dtype=np.float32)[None, :] * (1.0 - ease)[:, None]
		drop[:, 0] += 0.18 * np.sin(tf * 2.1 + sp) * (1.0 - ease)
		drop[:, 1] += 0.18 * np.cos(tf * 1.7 + sp * 1.3) * (1.0 - ease)
		vis = np.clip((tf - (self.settled_land - 2.2)) / 0.5, 0.0, 1.0)
		st.write(self.settled_pos + drop, st.base_size * vis)

		# Heroes: the one that finds her hand, the one on the sleeper's cheek, the one on Hayul's palm.
		B = self.gma
		hand = getattr(self, "_stain_hero", None) or (B.arm.matrix_world @ B.arm.pose.bones["hand_L"].head)
		self.hero(0, f, 145, 170, hand + Vector((0, 0, 0.004)), hand + Vector((-1.6, 1.1, 1.9)), 222, 0.0045)
		cheek = self.sleeper_arm.matrix_world @ Vector((0.0, -0.75, 0.30))
		self.hero(1, f, 262, 280, cheek, cheek + Vector((0.8, 0.6, 1.4)), 290, 0.0045)
		H = self.hayul
		palm = H.arm.matrix_world @ H.arm.pose.bones["hand_R"].tail + Vector((0, 0, 0.02))
		self.hero(2, f, 300, 326, palm, palm + Vector((0.9, 0.8, 1.6)), 361, 0.005)

	def hero(self, i, f, start, land, target, origin, gone, radius):
		ob, e, lo = self.heroes[i]
		if f < start - 2 or f > gone:
			ob.hide_render = True
			lo.data.energy = 0.0
			return
		ob.hide_render = False
		k = smooth(start, land, f)
		# A falling seed: it drifts down in loose S-curves, slowing as it settles.
		p = Vector(origin).lerp(Vector(target), k)
		p += flutter(i * 3.7, f / FPS * 2.2, 0.18 * (1.0 - k))
		ob.location = p
		ob.scale = Vector((radius, radius, radius)) * (1.0 + 0.15 * math.sin(f * 0.9))
		e.inputs["Strength"].default_value = 14.0 * (1.0 - 0.6 * smooth(land + 8, gone, f))
		lo.location = p
		lo.data.energy = 0.25 * (1.0 + 2.0 * smooth(land - 6, land, f))

	# ---- the five shots -------------------------------------------------------------------------------------------

	@property
	def shots(self):
		return [(1, 72, self.shot1), (73, 144, self.shot2), (145, 190, self.shot3a), (191, 216, self.shot3b),
				(217, 262, self.shot4), (263, 288, self.shot4b), (289, 360, self.shot5)]

	def shot1(self, f):
		# Wide over the shrunken pond toward grandmother's house; a slow descent and push in.
		k = smoother(1, 72, f)
		pos = lerpv((-18.5, -6.5, 5.4), (-17.0, -3.4, 3.4), k)
		tgt = lerpv((-9.0, 14.0, 1.6), (-9.5, 13.0, 1.3), k)
		self.look(pos, tgt, 30.0, focus=G(-10.0, -10.0), fstop=11.0)

	def shot2(self, f):
		# Beside her on the mud, sliding a little as she goes down.
		d, water, kneel, start = self.shore()
		side = Vector((-d.y, d.x, 0.0))
		k = smoother(73, 144, f)
		base = kneel + side * lerp(-2.9, -2.4, k) + d * lerp(0.9, 0.4, k)
		pos = Vector((base.x, base.y, ground_height(base.x, base.y) + lerp(0.95, 0.70, k)))
		aimp = self.gma.arm.location + Vector((0, 0, lerp(0.75, 0.45, smooth(96, 116, f)))) - d * 0.25
		self.look(pos, aimp, 45.0, focus=self.gma.arm.location + Vector((0, 0, 0.6)), fstop=2.8)

	def shot3a(self, f):
		# Behind her, at her hands on the small of her back; the spore comes down into them. The water beyond blurs.
		B = self.gma
		hand = B.arm.matrix_world @ B.arm.pose.bones["hand_L"].head
		back = Vector(B.arm.matrix_world.to_3x3() @ Vector((0, 1, 0))).normalized()
		side = Vector((-back.y, back.x, 0.0))
		pos = hand + back * lerp(2.3, 1.9, smoother(145, 190, f)) + side * 0.35 + Vector((0, 0, 0.30))
		self.look(pos, hand + Vector((0, 0, 0.10)), 85.0, focus=hand, fstop=2.0)

	def shot3b(self, f):
		# In front, low: the hand brought round, the sleeve pulled over it, then the yawn.
		B = self.gma
		front = Vector(B.arm.matrix_world.to_3x3() @ Vector((0, -1, 0))).normalized()
		side = Vector((-front.y, front.x, 0))
		face = B.arm.matrix_world @ B.arm.pose.bones["head"].head + Vector((0, 0, 0.05))
		hand = B.arm.matrix_world @ B.arm.pose.bones["hand_L"].head
		k = smooth(200, 212, f)
		tgt = hand.lerp(face, 0.35 + 0.55 * k)
		pos = B.arm.location + front * 1.75 + side * 0.50 + Vector((0, 0, 0.95))
		self.look(pos, tgt, 60.0, focus=tgt, fstop=2.4)

	def shot4(self, f):
		# Up and away from her into the wide: the hill, and the spores pouring over it toward the village.
		B = self.gma
		k = smoother(217, 262, f)
		start = B.arm.location + Vector((-2.2, -2.6, 1.0))
		end = Vector((-24.0, -14.0, 13.0))
		pos = start.lerp(end, k)
		tgt = (B.arm.location + Vector((0, 0, 1.0))).lerp(Vector((-2.0, 30.0, 8.0)), smooth(217, 250, f))
		self.look(pos, tgt, lerp(32.0, 24.0, k), focus=tgt, fstop=8.0)

	def shot4b(self, f):
		# The neighbour asleep on the bench since last night; a spore settles on the cheek, the moss answers.
		cheek = self.sleeper_arm.matrix_world @ Vector((0.0, -0.75, 0.30))
		k = smoother(263, 288, f)
		pos = cheek + Vector((0.95, -0.45, 0.85)) + Vector((-0.12, 0.05, -0.05)) * k
		self.look(pos, cheek + Vector((0, 0, -0.02)), 60.0, focus=cheek, fstop=2.4)

	def shot5(self, f):
		# Hayul in the yard, face up into the falling glow; then out and up over the whole village.
		H = self.hayul
		head = H.arm.matrix_world @ H.arm.pose.bones["head"].head
		near = H.arm.location + Vector((0.5, -2.3, 1.05))
		far = Vector((17.0, -22.0, 19.0))
		k = smoother(326, 360, f) ** 1.4
		pos = near.lerp(far, k)
		tgt = (head + Vector((0, 0, 0.05))).lerp(G(-6.0, -6.0, 0.0), smoother(326, 360, f))
		self.look(pos, tgt, lerp(45.0, 30.0, k), focus=tgt, fstop=lerp(2.4, 11.0, k))


def frame_list(spec):
	out = []
	for part in spec.split(","):
		if "-" in part:
			a, b = part.split("-")
			out += list(range(int(a), int(b) + 1))
		elif part:
			out.append(int(part))
	return out


def main():
	args = core.args_after_dashes()
	opts = {"--frames": "1-%d" % LAST, "--scale": "100", "--out": OUT_DIR, "--samples": "96"}
	i = 0
	while i < len(args):
		if args[i] in opts and i + 1 < len(args):
			opts[args[i]] = args[i + 1]
			i += 2
		else:
			i += 1
	skip_done = "--fresh" not in args
	out = opts["--out"]
	os.makedirs(out, exist_ok=True)
	t0 = time.time()
	op = Opening(int(opts["--scale"]), int(opts["--samples"]))
	print("CINEMA_SCENE %.1fs" % (time.time() - t0))
	if "--where" in args:
		for name in ("grandma", "player", "sleeper"):
			for o in _built[name][0]:
				bpy.context.view_layer.update()
				bb = [o.matrix_world @ Vector(c) for c in o.bound_box]
				print("CINEMA_WHERE", name, o.name, o.hide_render, [round(sum(c[i] for c in bb) / 8, 2) for i in range(3)], len(o.data.vertices), [m.type for m in o.modifiers])
	if "--save" in args:
		bpy.ops.wm.save_as_mainfile(filepath=os.path.join(ART, "cinema", "opening.blend"), compress=True)
	for f in frame_list(opts["--frames"]):
		path = os.path.join(out, "f%04d.png" % f)
		if skip_done and os.path.exists(path):
			continue
		t1 = time.time()
		op.frame(f)
		if "--where" in args:
			dg = bpy.context.evaluated_depsgraph_get()
			for name in ("grandma", "player", "sleeper"):
				for o in _built[name][0]:
					e = o.evaluated_get(dg)
					bb = [e.matrix_world @ Vector(c) for c in e.bound_box]
					lo = [round(min(c[i] for c in bb), 2) for i in range(3)]
					hi = [round(max(c[i] for c in bb), 2) for i in range(3)]
					print("CINEMA_WHERE", f, name, o.name, lo, hi, len(e.data.vertices), o.visible_get(), [c.name for c in o.users_collection], [(m.name if m else None) for m in o.data.materials][:6], o.parent.name if o.parent else None)
			print("CINEMA_CAM", f, [round(v, 2) for v in op.cam.location], round(op.cam.data.lens, 1), "bucket", [round(v, 2) for v in op.bucket.location])
		op.scene.render.filepath = path
		bpy.ops.render.render(write_still=True)
		print("CINEMA_FRAME %d %.1fs" % (f, time.time() - t1), flush=True)


main()
