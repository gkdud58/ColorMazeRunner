#version 330 core
in vec2 uv;
out vec4 FragColor;

uniform sampler2D maskTex;	//--- 지금까지 가본 곳은 1(밝게), 안 가본 곳은 0(검게)

void main(void)
{
	float visited = texture(maskTex, uv).r;
	FragColor = vec4(visited, visited, visited, 1.0);	//--- 곱하기 블렌딩으로 미니맵 색에 덧씌움
}
