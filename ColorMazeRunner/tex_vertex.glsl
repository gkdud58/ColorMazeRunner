#version 330 core
layout (location = 0) in vec3 vPosition;	//--- 위치 변수: attribute position 0
layout (location = 1) in vec2 vTexCoord;	//--- 텍스처 좌표 변수: attribute position 1

out vec2 TexCoord;		//--- 프래그먼트 세이더에게 전달

uniform mat4 modelTransform;		//--- 모델링 변환 행렬
uniform mat4 viewTransform;			//--- 뷰잉 변환 행렬
uniform mat4 projectionTransform;	//--- 투영 변환 행렬

void main(void)
{
	gl_Position = projectionTransform * viewTransform * modelTransform * vec4 (vPosition, 1.0);
	TexCoord = vTexCoord;
}
