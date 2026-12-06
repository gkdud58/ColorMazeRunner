#version 330 core
in vec3 FragPos;
in vec3 Normal;
in vec2 TexCoord;
out vec4 FragColor;

uniform vec3 lightPos;     //--- 조명 위치
uniform vec3 lightColor;   //--- 조명 색
uniform vec3 objectColor;  //--- 객체 색
uniform vec3 topColor;     //--- 추가: 윗면 색
uniform vec3 viewPos;      //--- 카메라 위치
uniform bool lightOn;      //--- m: 조명 켜기/끄기
uniform bool unlit;        //--- true: 조명 계산 없이 objectColor 그대로 (조명 표시 도형, 궤도)

uniform vec3 fogColor;
uniform vec2 fogMin;
uniform vec2 fogMax;
uniform vec2 fogMin2;
uniform vec2 fogMax2;
uniform float fogMargin;
uniform float fogDensity;

uniform sampler2D outTexture;  //--- 강의 네이밍
uniform bool useTexture;

void main()
{
	vec3 normalVector = normalize(Normal);

	vec3 baseColor;
	if (useTexture) {
		vec4 texColor = texture(outTexture, TexCoord);
		if (texColor.a < 0.1)
			discard;             //--- 배경 투명한 부분은 안 그림

		baseColor = texColor.rgb * objectColor;   // 페인트
	}
	else {
		baseColor = objectColor;
		if (dot(normalVector, vec3(0.0, 1.0, 0.0)) > 0.9) {
			baseColor = topColor;   //--- 윗면이면 색 교체
		}
	}

	if (unlit) {
		FragColor = vec4(baseColor, 1.0);
		return;
	}

	//--- 주변 조명 (조명이 꺼져도 완전히 까맣지는 않게 아주 약하게 남긴다)
	float ambientStrength = 0.08;
	vec3 ambient = ambientStrength * vec3(1.0);
	if (lightOn) {
		ambientStrength = 0.3;
		ambient = ambientStrength * lightColor;
	}

	vec3 diffuse = vec3(0.0);
	vec3 specular = vec3(0.0);
	if (lightOn) {
		//--- 산란 반사 조명
		vec3 lightDir = normalize(lightPos - FragPos);
		float diffuseLight = max(dot(normalVector, lightDir), 0.0);
		diffuse = diffuseLight * lightColor;

		//--- 거울 반사 조명
		float shininess = 64.0;
		vec3 viewDir = normalize(viewPos - FragPos);
		vec3 reflectDir = reflect(-lightDir, normalVector);
		float specularLight = max(dot(viewDir, reflectDir), 0.0);
		specularLight = pow(specularLight, shininess);
		specular = 0.8 * specularLight * lightColor;
	}

	vec3 result = (ambient + diffuse + specular) * baseColor;

	float edgeDist1 = min(
		min(FragPos.x - fogMin.x, fogMax.x - FragPos.x),
		min(FragPos.z - fogMin.y, fogMax.y - FragPos.z)
	);
	float areaFactor1 = clamp(edgeDist1 / fogMargin, 0.0, 1.0);

	float edgeDist2 = min(
		min(FragPos.x - fogMin2.x, fogMax2.x - FragPos.x),
		min(FragPos.z - fogMin2.y, fogMax2.y - FragPos.z)
	);
	float areaFactor2 = clamp(edgeDist2 / fogMargin, 0.0, 1.0);

	float areaFactor = max(areaFactor1, areaFactor2);  //--- 둘 중 하나라도 안쪽이면 적용

	float camDist = length(viewPos - FragPos);
	float distFactor = 1.0 - exp(-0.08 * camDist);  // 0.035는 안개 짙어지는 속도, 값 키우면 더 빨리 뿌옇게 됨

	float fogFactor = areaFactor * distFactor * fogDensity;
	result = mix(result, fogColor, fogFactor);
	
	FragColor = vec4(result, 1.0);
}
