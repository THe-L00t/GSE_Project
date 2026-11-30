#version 330

in vec2 v_TexCoord;
in vec4 v_Color;
in vec2 v_Pixel;

uniform sampler2D u_Atlas;
uniform int   u_Mode;     // 0 plain glyphs, 1 the game's name on the title screen
uniform float u_Time;
uniform float u_Reveal;   // [0,1] the name gathering out of the mist
uniform vec4  u_Box;      // the name's pixel rectangle: left, top, width, height

layout(location = 0) out vec4 FragColor;

float Hash12(vec2 p)
{
	return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453);
}

float ValueNoise(vec2 p)
{
	vec2 i = floor(p);
	vec2 f = fract(p);
	f = f * f * (3.0 - 2.0 * f);
	float a = Hash12(i);
	float b = Hash12(i + vec2(1.0, 0.0));
	float c = Hash12(i + vec2(0.0, 1.0));
	float d = Hash12(i + vec2(1.0, 1.0));
	return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
}

float Fbm(vec2 p)
{
	float sum = 0.0;
	float amp = 0.5;
	for (int i = 0; i < 4; ++i)
	{
		sum += ValueNoise(p) * amp;
		p = p * 2.03 + vec2(17.0, 9.0);
		amp *= 0.5;
	}
	return sum;
}

void main()
{
	float ink = texture(u_Atlas, v_TexCoord).r;
	if (u_Mode == 0)
	{
		FragColor = vec4(v_Color.rgb, v_Color.a * ink);
		return;
	}

	// Across the name in units of its height: x to the right, y down from the top.
	vec2 p = (v_Pixel - u_Box.xy) / u_Box.w;

	// The letters gather out of the mist patch by patch, and the mist keeps drifting through them.
	float drift = Fbm(p * 2.6 + vec2(u_Time * 0.04, -u_Time * 0.02));
	float shown = smoothstep(drift - 0.18, drift + 0.18, u_Reveal * 1.4 - 0.2);

	// Moss grows up from the feet of the letters with a ragged edge, and a few specks reach higher.
	float ragged = Fbm(p * 7.0 + 3.1);
	float moss = smoothstep(0.62, 0.92, p.y + (ragged - 0.5) * 0.55);
	float specks = step(0.82, ValueNoise(p * 38.0)) * smoothstep(0.35, 0.7, p.y) * 0.6;
	moss = max(moss, specks);
	vec3 mossColor = mix(vec3(0.22, 0.34, 0.20), vec3(0.42, 0.56, 0.30), ValueNoise(p * 24.0));
	vec3 color = mix(v_Color.rgb, mossColor, moss * 0.9);

	// Now and then a spore-teal glint runs across the bare letters.
	float sweep = fract(u_Time * 0.07) * 3.0 - 1.0;
	float across = (p.x * 0.35 - p.y * 0.25 - sweep) * 9.0;
	float glint = exp(-across * across);
	color += vec3(0.40, 0.95, 0.80) * glint * 0.5 * (1.0 - moss);

	FragColor = vec4(color, v_Color.a * ink * shown);
}
