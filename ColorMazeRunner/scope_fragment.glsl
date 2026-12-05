#version 330 core
in vec2 UV;
out vec4 FragColor;

uniform sampler2D lensTex;

void main()
{
	//--- 원 밖이면 안 그림 (중심에서 0.5 넘게 벗어나면 버림)
	vec2 centered = UV - vec2(0.5);
	float dist = length(centered);
	if (dist > 0.5)
		discard;

	vec4 texColor = texture(lensTex, UV);

	//--- 알파가 0.5 근처면 몬스터 표시: 이미 보색이니 반전하지 않고 그대로 보여줌
	if (texColor.a < 0.75)
		FragColor = vec4(texColor.rgb, 1.0);
	else
		//--- 나머지(벽/아이템/배경)는 색상 반전(네거티브)
		FragColor = vec4(vec3(1.0) - texColor.rgb, 1.0);

	//--- 렌즈 둘레를 따라 검은 원(테두리)을 두름
	const float RING_WIDTH = 0.02;
	if (dist > 0.5 - RING_WIDTH)
		FragColor = vec4(0.0, 0.0, 0.0, 1.0);

	//--- 렌즈 가운데에 조준점(십자선)
	const float CROSS_HALF = 0.03;
	const float CROSS_THICK = 0.004;
	if ((abs(centered.x) < CROSS_THICK && abs(centered.y) < CROSS_HALF) ||
		(abs(centered.y) < CROSS_THICK && abs(centered.x) < CROSS_HALF))
		FragColor = vec4(0.0, 0.0, 0.0, 1.0);
}