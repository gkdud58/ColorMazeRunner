#version 330 core
in vec2 TexCoord;		//--- 버텍스 세이더에게서 전달 받음
out vec4 FragColor;	//--- 색상 출력

uniform sampler2D outTexture;	//--- 텍스처 샘플러
uniform float texScale;		//--- 1.0: 원래 크기(면 전체), 0.5면 절반 크기로 작아져서 가운데 보임

uniform vec3 tintColor;
uniform vec3 compColor;      //--- 이 몬스터의 보색 (스코프 반전렌즈를 통과하면 이 색으로 보이게)
uniform int flatColorMode;   //--- 0: 평소(텍스처 그대로), 1: 스코프용(텍스처 무시하고 고유색 단색)

void main(void)
{
	//--- 면 중앙을 기준으로 텍스처 좌표를 texScale만큼 확대/축소해서 샘플링
	vec2 uv = (TexCoord - vec2(0.5)) / texScale + vec2(0.5);

	if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0) {
		if (flatColorMode == 1)
			discard;	//--- 스코프 모드: 여백은 그냥 안 그림 (실루엣만 보이게)
		FragColor = vec4(1.0, 1.0, 1.0, 1.0);	//--- 이미지 범위 밖(여백)은 흰색으로 채움
	}
	else {
		vec4 texColor = texture(outTexture, uv);
		if (texColor.a < 0.1)
			discard;   // 투명 배경은 안 그림

		if (flatColorMode == 1)
			//--- 텍스처(모양)는 그대로 두고 색만 보색으로 덮어씀
			//--- alpha를 0.5로 표시해서 "이미 보색이니 렌즈에서 또 반전하지 마라"는 신호로 씀
			FragColor = vec4(texColor.rgb * compColor, 0.5);
		else
			//--- 평소에도 텍스처(모양)는 그대로, 색만 몬스터 고유색으로 덮어씀
			FragColor = vec4(texColor.rgb * tintColor, texColor.a);
	}
}
