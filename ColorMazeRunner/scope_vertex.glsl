#version 330 core
layout (location = 0) in vec2 vPos;
layout (location = 1) in vec2 vUV;

out vec2 UV;

uniform mat4 model;
uniform mat4 view;
uniform mat4 projection;

void main()
{
	gl_Position = projection * view * model * vec4(vPos, 0.0, 1.0);
	UV = vUV;
}