#version 330

// A decoded film frame on a screen quad (Overlay.vs). Row 0 of the image is its top.

in vec2 v_UV;

uniform sampler2D u_Image;
uniform float u_Alpha;

out vec4 FragColor;

void main()
{
	vec3 c = texture(u_Image, vec2(v_UV.x, 1.0 - v_UV.y)).rgb;
	FragColor = vec4(c, u_Alpha);
}
