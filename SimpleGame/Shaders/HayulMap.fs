#version 330

// Hayul's own map, on a newer sheet taped to the south edge of her grandmother's, where the lone tree is: plain
// pencil in a less practised hand. A place she is sent to gets a cross in a dashed ring; once she has been there,
// it is drawn. Positions arrive in world units and are laid onto the paper here, north up, the same scale both
// ways. Paper coordinates are pixels from the top-left corner.

in vec2 v_UV;

uniform vec2  u_Size;        // the paper in pixels
uniform vec4  u_World;       // x0, z0, width, depth of the ground the paper covers
uniform vec4  u_Sites[9];    // lone tree, pylon, parents, great tree, hardware store, water tower, garden, temple, umbrella: world x, z, 0 not yet 1 marked 2 drawn
uniform vec4  u_Player;      // world x, z, shown
uniform float u_Time;

layout(location = 0) out vec4 FragColor;

const vec3 kPencil = vec3(0.30, 0.28, 0.27);
const vec3 kHayul = vec3(0.86, 0.32, 0.14);
const vec3 kTape = vec3(0.86, 0.84, 0.74);

float hash12(vec2 p)
{
	vec3 p3 = fract(vec3(p.xyx) * 0.1031);
	p3 += dot(p3, p3.yzx + 33.33);
	return fract((p3.x + p3.y) * p3.z);
}

float valueNoise(vec2 p)
{
	vec2 i = floor(p);
	vec2 f = fract(p);
	f = f * f * (3.0 - 2.0 * f);
	float a = hash12(i);
	float b = hash12(i + vec2(1.0, 0.0));
	float c = hash12(i + vec2(0.0, 1.0));
	float d = hash12(i + vec2(1.0, 1.0));
	return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
}

vec2 ToPaper(vec2 world)
{
	return (world - u_World.xy) / u_World.zw * u_Size;
}

float Segment(vec2 p, vec2 a, vec2 b)
{
	vec2 pa = p - a;
	vec2 ba = b - a;
	float h = clamp(dot(pa, ba) / dot(ba, ba), 0.0, 1.0);
	return length(pa - ba * h);
}

float BoxEdge(vec2 q, vec2 extent)
{
	vec2 d = abs(q) - extent;
	return abs(length(max(d, 0.0)) + min(max(d.x, d.y), 0.0));
}

float Lead(float d, float width, vec2 p)
{
	float line = 1.0 - smoothstep(width * 0.5, width * 0.5 + 1.0, d);
	return line * (0.62 + 0.38 * hash12(floor(p * 0.9)));
}

float Hatch(vec2 p, float spacing, float flip)
{
	float t = fract((p.x + flip * p.y) / spacing);
	return smoothstep(0.55, 0.95, abs(t * 2.0 - 1.0));
}

vec3 Mark(vec3 c, vec3 ink, float a)
{
	return mix(c, ink, clamp(a, 0.0, 1.0));
}

// The drawings, in units of about a pixel on a sheet 640 pixels tall, centred on the place, north up.

float House(vec2 q)
{
	float body = BoxEdge(q - vec2(0.0, 2.0), vec2(5.0, 3.5));
	float roof = min(Segment(q, vec2(-6.5, -1.5), vec2(0.0, -6.5)), Segment(q, vec2(0.0, -6.5), vec2(6.5, -1.5)));
	return min(body, roof);
}

float LoneCrown(vec2 q)
{
	return min(min(length(q - vec2(0.0, -13.0)) - 8.0, length(q - vec2(-6.0, -8.5)) - 6.0), length(q - vec2(6.0, -8.5)) - 6.0);
}

float GreatCrown(vec2 q)
{
	float d = min(length(q - vec2(0.0, -17.0)) - 12.0, length(q - vec2(0.0, -26.0)) - 8.0);
	return min(d, min(length(q - vec2(-10.0, -11.0)) - 8.0, length(q - vec2(10.0, -11.0)) - 8.0));
}

float LoneTree(vec2 q)
{
	return min(abs(LoneCrown(q)), Segment(q, vec2(0.0, -4.0), vec2(0.0, 6.0)));
}

float Pylon(vec2 q)
{
	float d = min(Segment(q, vec2(-6.0, 11.0), vec2(-1.5, -15.0)), Segment(q, vec2(6.0, 11.0), vec2(1.5, -15.0)));
	d = min(d, Segment(q, vec2(-9.0, -10.0), vec2(9.0, -10.0)));
	d = min(d, Segment(q, vec2(-7.0, -4.0), vec2(7.0, -4.0)));
	d = min(d, min(Segment(q, vec2(-5.0, 9.0), vec2(3.5, -3.0)), Segment(q, vec2(5.0, 9.0), vec2(-3.5, -3.0))));
	return min(d, abs(length((q - vec2(0.0, 13.0)) * vec2(0.45, 1.2)) - 4.0));
}

float Parents(vec2 q)
{
	float d = 1e3;
	for (int k = 0; k < 2; ++k)
	{
		vec2 o = q - vec2(0.0, k == 0 ? -3.5 : 3.5);
		d = min(d, abs(Segment(o, vec2(-3.0, 0.0), vec2(8.0, 0.0)) - 2.2));
		d = min(d, abs(length(o - vec2(-7.5, 0.0)) - 2.5));
	}
	return d;
}

float GreatTree(vec2 q)
{
	float d = abs(GreatCrown(q));
	d = min(d, abs(Segment(q, vec2(0.0, -6.0), vec2(0.0, 7.0)) - 2.0));
	d = min(d, min(Segment(q, vec2(0.0, 8.0), vec2(-8.0, 11.0)), Segment(q, vec2(0.0, 8.0), vec2(8.0, 11.0))));
	return min(d, House(q - vec2(21.0, 4.0)));
}

float Store(vec2 q)
{
	float d = BoxEdge(q - vec2(0.0, 2.0), vec2(9.0, 6.0));
	d = min(d, BoxEdge(q - vec2(0.0, -7.0), vec2(7.0, 2.2)));
	d = min(d, BoxEdge(q - vec2(-3.0, 5.0), vec2(2.0, 3.0)));
	return min(d, BoxEdge(q - vec2(4.0, 1.0), vec2(2.0, 1.6)));
}

float WaterTower(vec2 q)
{
	float d = BoxEdge(q - vec2(0.0, -12.0), vec2(7.0, 5.0));
	d = min(d, min(Segment(q, vec2(-7.0, -17.0), vec2(0.0, -21.0)), Segment(q, vec2(0.0, -21.0), vec2(7.0, -17.0))));
	d = min(d, min(Segment(q, vec2(-5.0, -7.0), vec2(-7.0, 11.0)), Segment(q, vec2(5.0, -7.0), vec2(7.0, 11.0))));
	d = min(d, Segment(q, vec2(-6.0, 2.0), vec2(6.0, 2.0)));
	return min(d, Segment(q, vec2(-5.8, -3.0), vec2(6.6, 8.0)));
}

float Garden(vec2 q)
{
	float d = Segment(q, vec2(-15.0, -7.0), vec2(15.0, -7.0));
	d = min(d, Segment(q, vec2(-15.0, 9.0), vec2(15.0, 9.0)));
	for (int k = 0; k < 5; ++k)
	{
		vec2 f = vec2(-12.0 + 6.0 * float(k), (k == 1 || k == 3) ? 0.0 : 2.5);
		d = min(d, abs(length(q - f) - 2.2));
		d = min(d, Segment(q, f + vec2(0.0, 2.2), vec2(f.x, 9.0)));
	}
	return d;
}

float Temple(vec2 q)
{
	float d = Segment(q, vec2(-12.0, -7.0), vec2(-8.0, -10.0));
	d = min(d, Segment(q, vec2(-8.0, -10.0), vec2(8.0, -10.0)));
	d = min(d, Segment(q, vec2(8.0, -10.0), vec2(12.0, -7.0)));
	d = min(d, min(Segment(q, vec2(-12.0, -7.0), vec2(-13.5, -9.5)), Segment(q, vec2(12.0, -7.0), vec2(13.5, -9.5))));
	d = min(d, Segment(q, vec2(-6.0, -9.0), vec2(-6.0, 8.0)));
	d = min(d, Segment(q, vec2(6.0, -9.0), vec2(6.0, 2.0)));
	return min(d, Segment(q, vec2(-10.0, 8.0), vec2(10.0, 8.0)));
}

float Umbrella(vec2 q)
{
	float canopy = q.y < 0.0 ? abs(length(q) - 10.0) : 1e3;
	float d = min(canopy, Segment(q, vec2(-10.0, 0.0), vec2(10.0, 0.0)));
	d = min(d, Segment(q, vec2(0.0, -10.0), vec2(0.0, 9.0)));
	return min(d, q.y > 9.0 ? abs(length(q - vec2(2.0, 9.0)) - 2.0) : 1e3);
}

float Drawing(int i, vec2 q)
{
	if (i == 0) return LoneTree(q);
	if (i == 1) return Pylon(q);
	if (i == 2) return Parents(q);
	if (i == 3) return GreatTree(q);
	if (i == 4) return Store(q);
	if (i == 5) return WaterTower(q);
	if (i == 6) return Garden(q);
	if (i == 7) return Temple(q);
	return Umbrella(q);
}

void main()
{
	vec2 p = vec2(v_UV.x, 1.0 - v_UV.y) * u_Size;

	// Paper: newer than hers, paler and less browned, folded once across.
	float fiber = valueNoise(p * vec2(0.6, 0.05)) * 0.5 + valueNoise(p * 0.25) * 0.5;
	float stain = smoothstep(0.62, 0.90, valueNoise(p * 0.012 + 8.3));
	vec2 toEdge = min(p, u_Size - p);
	float edge = min(toEdge.x, toEdge.y);
	vec3 c = vec3(0.93, 0.90, 0.80) * (0.93 + 0.09 * fiber);
	c *= 1.0 - 0.06 * stain;
	c *= mix(0.87, 1.0, smoothstep(0.0, 40.0, edge + valueNoise(p * 0.05) * 14.0));
	float crease = abs(p.y - u_Size.y * 0.5);
	c *= 1.0 - 0.07 * (1.0 - smoothstep(0.0, 1.5, crease));
	c *= 1.0 + 0.03 * (smoothstep(1.0, 2.0, crease) - smoothstep(2.0, 5.0, crease));

	float k = u_Size.y / 640.0;
	vec2 shake = vec2(valueNoise(p * 0.11), valueNoise(p * 0.11 + 5.0)) - 0.5;
	float pulse = 0.55 + 0.35 * sin(u_Time * 2.4);
	for (int i = 0; i < 9; ++i)
	{
		vec4 s = u_Sites[i];
		if (s.z < 0.5) continue;
		vec2 q = (p - ToPaper(s.xy)) / k + shake * 1.4;
		if (s.z < 1.5)
		{
			// Where she is sent: a cross, and a dashed ring that will not sit still.
			float a = atan(q.y, q.x);
			float dashes = step(0.42, fract(a * 14.0 / 6.2831853 + u_Time * 0.15));
			float ring = Lead(abs(length(q) - 13.0) * k, 1.3, p) * dashes;
			float x = min(Segment(q, vec2(-5.0, -5.0), vec2(5.0, 5.0)), Segment(q, vec2(-5.0, 5.0), vec2(5.0, -5.0)));
			c = Mark(c, kPencil, max(ring * pulse, Lead(x * k, 1.6, p) * 0.9));
			continue;
		}
		if (i == 3) c = Mark(c, kPencil, (1.0 - step(0.0, GreatCrown(q))) * Hatch(p, 4.0, 1.0) * 0.22);
		c = Mark(c, kPencil, Lead(Drawing(i, q) * k, 1.3, p) * 0.85);
	}

	// Two strips of tape along the top, where it hangs from her sheet.
	for (int t = 0; t < 2; ++t)
	{
		vec2 o = p - vec2(u_Size.x * (t == 0 ? 0.22 : 0.78), 4.0);
		float tape = 1.0 - smoothstep(-0.5, 0.5, max(abs(o.x) - 22.0, abs(o.y) - 9.0));
		c = Mark(c, kTape * (0.95 + 0.05 * hash12(floor(p * 0.5))), tape * 0.55);
	}

	// Hayul: a dot where she stands, a ring running out from it; off the paper, an arrow on its edge.
	if (u_Player.z > 0.5)
	{
		vec2 me = ToPaper(u_Player.xy);
		vec2 held = clamp(me, vec2(14.0), u_Size - 14.0);
		vec2 m = p - held;
		if (distance(me, held) < 0.5)
		{
			float spot = 1.0 - smoothstep(3.0, 4.2, length(m));
			float run = fract(u_Time * 0.7);
			float ring = (1.0 - smoothstep(0.6, 1.6, abs(length(m) - (5.0 + run * 10.0)))) * (1.0 - run);
			c = Mark(c, kHayul, max(spot, ring * 0.8));
		}
		else
		{
			vec2 dir = normalize(me - held);
			vec2 l = vec2(dot(m, dir), dot(m, vec2(-dir.y, dir.x)));
			float arrow = clamp(min(l.x + 4.0, (6.0 - l.x) - abs(l.y) * 1.1), 0.0, 1.0);
			c = Mark(c, kHayul, arrow);
		}
	}

	float ragged = edge - (valueNoise(p * 0.08) * 3.0 + valueNoise(p * 0.5));
	FragColor = vec4(c, smoothstep(0.0, 1.5, ragged));
}
