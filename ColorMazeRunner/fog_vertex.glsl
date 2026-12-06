#version 330 core
layout (location = 0) in vec2 aPos;	//--- 화면 전체를 덮는 사각형 (-1~1)
layout (location = 1) in vec2 aUV;		//--- 방문 마스크 텍스처 좌표 (0~1)

out vec2 uv;

void main(void)
{
	uv = aUV;
	gl_Position = vec4(aPos, 0.0, 1.0);
}
