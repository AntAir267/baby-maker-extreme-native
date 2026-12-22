#version 450
layout(set = 0, binding = 0) uniform sampler2D tex;
layout(location = 0) in vec2 uv;
layout(location = 1) in vec4 color;
layout(location = 0) out vec4 out_color;

void main()
{
	out_color = texture(tex, uv) * color;
	if (out_color.a < 0.5 / 255.0) discard;   // clear parts must not hide what is behind them
}
