#version 330 core
in vec2 TexCoord;		//--- 버텍스 세이더에게서 전달 받음
out vec4 FragColor;	//--- 색상 출력

uniform sampler2D outTexture;	//--- 텍스처 샘플러
uniform float texScale;		//--- 1.0: 원래 크기(면 전체), 0.5면 절반 크기로 작아져서 가운데 보임

uniform vec3 tintColor;

void main(void)
{
	//--- 면 중앙을 기준으로 텍스처 좌표를 texScale만큼 확대/축소해서 샘플링
	vec2 uv = (TexCoord - vec2(0.5)) / texScale + vec2(0.5);

	if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0)
		FragColor = vec4(1.0, 1.0, 1.0, 1.0);	//--- 이미지 범위 밖(여백)은 흰색으로 채움
	else {
		vec4 texColor = texture(outTexture, uv);
		if (texColor.a < 0.1)
			discard;   // 투명 배경은 안 그림
		FragColor = texColor;
	}
}
