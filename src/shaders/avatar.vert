#version 450
// The avatar: vertices already in the game's clip space (y up) and lit (src/antavatar).
layout(location = 0) in vec4 in_pos;
layout(location = 1) in vec4 in_color;
layout(location = 2) in vec2 in_uv;
layout(location = 0) out vec2 uv;
layout(location = 1) out vec4 color;

void main()
{
	uv = in_uv;
	color = in_color;
	gl_Position = vec4(in_pos.x, -in_pos.y, in_pos.z, in_pos.w);
}
