#include "gun.h"
#include "Shader.h"
#include "Camera.h"
#include "stb_image.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>
#include <GL/glew.h>
#include <GL/glfw3.h>
#include <gl/glm/glm.hpp>
#include <gl/glm/gtc/matrix_transform.hpp>

//--- 총의 로컬 좌표계: 카메라 기준과 같게 -z가 앞(총구 방향), +x 오른쪽, +y 위
//--- 길이 단위는 월드와 같다 (플레이어 눈 높이 1.0 기준으로 총 전체 길이 약 0.8)

namespace {
	struct Mesh {
		GLuint vao = 0, vbo = 0;
		int count = 0;
	};

	Mesh boxMesh;        //--- 상자 (화면 십자 조준선에 사용)

	//--- 실제 들고 있는 총: M4 + 스코프 (텍스처 입힌 obj 모델)
	struct TexMesh { GLuint vao = 0; int count = 0; };
	TexMesh m4Mesh;
	TexMesh scopeMesh;
	GLuint gunTex = 0;

	//--- 위치(3) + 법선(3)을 data에 하나 추가
	void push(std::vector<float>& data, const glm::vec3& p, const glm::vec3& n)
	{
		data.push_back(p.x); data.push_back(p.y); data.push_back(p.z);
		data.push_back(n.x); data.push_back(n.y); data.push_back(n.z);
	}

	Mesh upload(const std::vector<float>& data)
	{
		Mesh m;
		m.count = (int)(data.size() / 6);
		glGenVertexArrays(1, &m.vao);
		glBindVertexArray(m.vao);
		glGenBuffers(1, &m.vbo);
		glBindBuffer(GL_ARRAY_BUFFER, m.vbo);
		glBufferData(GL_ARRAY_BUFFER, data.size() * sizeof(float), data.data(), GL_STATIC_DRAW);
		glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)0);                    // 위치
		glEnableVertexAttribArray(0);
		glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)(3 * sizeof(float)));  // 법선
		glEnableVertexAttribArray(1);
		return m;
	}

	//--- 한 변 1, 가운데가 원점인 상자
	Mesh makeBox()
	{
		std::vector<float> d;
		const glm::vec3 normals[6] = { {1,0,0}, {-1,0,0}, {0,1,0}, {0,-1,0}, {0,0,1}, {0,0,-1} };
		for (const glm::vec3& n : normals) {
			//--- 면의 두 접선 방향
			glm::vec3 u = (fabs(n.y) > 0.5f) ? glm::vec3(1, 0, 0) : glm::vec3(0, 1, 0);
			glm::vec3 v = glm::cross(n, u);
			glm::vec3 c = n * 0.5f;
			glm::vec3 p0 = c - u * 0.5f - v * 0.5f, p1 = c + u * 0.5f - v * 0.5f;
			glm::vec3 p2 = c + u * 0.5f + v * 0.5f, p3 = c - u * 0.5f + v * 0.5f;
			push(d, p0, n); push(d, p1, n); push(d, p2, n);
			push(d, p0, n); push(d, p2, n); push(d, p3, n);
		}
		return upload(d);
	}

	//--- M4/스코프 obj를 UV까지 살려서 읽는다 (법선은 면마다 다시 계산)
	TexMesh loadTexturedObj(const char* filename)
	{
		FILE* file;
		fopen_s(&file, filename, "r");
		if (!file) {
			perror("Error opening file");
			exit(EXIT_FAILURE);
		}

		char line[1024];
		std::vector<glm::vec3> positions;
		std::vector<glm::vec2> uvs;

		struct Corner { int p, t; };
		std::vector<std::vector<Corner>> polys;  //--- 면(삼각형~다각형)마다 코너 리스트

		while (fgets(line, sizeof(line), file)) {
			char* nl = strchr(line, '\n');
			if (nl) *nl = '\0';

			if (line[0] == 'v' && line[1] == ' ') {
				float x, y, z;
				sscanf_s(line + 2, "%f %f %f", &x, &y, &z);
				positions.push_back(glm::vec3(x, y, z));
			}
			else if (line[0] == 'v' && line[1] == 't' && line[2] == ' ') {
				float u, v;
				sscanf_s(line + 3, "%f %f", &u, &v);
				uvs.push_back(glm::vec2(u, v));
			}
			else if (line[0] == 'f' && line[1] == ' ') {
				std::vector<Corner> poly;
				char* ctx = nullptr;
				char* tok = strtok_s(line + 2, " ", &ctx);
				while (tok != nullptr) {
					int p = 0, t = 0, n = 0;
					if (sscanf_s(tok, "%d/%d/%d", &p, &t, &n) < 2)
						sscanf_s(tok, "%d", &p);
					Corner c;
					c.p = p - 1;
					c.t = t - 1;
					poly.push_back(c);
					tok = strtok_s(nullptr, " ", &ctx);
				}
				polys.push_back(poly);
			}
		}
		fclose(file);

		std::vector<float> d;  //--- 위치3 + 법선3 + uv2
		for (const std::vector<Corner>& poly : polys) {
			for (size_t i = 1; i + 1 < poly.size(); i++) {
				Corner c[3] = { poly[0], poly[i], poly[i + 1] };
				glm::vec3 p[3] = { positions[c[0].p], positions[c[1].p], positions[c[2].p] };
				glm::vec3 normal = glm::normalize(glm::cross(p[1] - p[0], p[2] - p[0]));

				for (int j = 0; j < 3; j++) {
					glm::vec2 uv(0.0f, 0.0f);
					if (c[j].t >= 0 && c[j].t < (int)uvs.size())
						uv = uvs[c[j].t];
					d.push_back(p[j].x); d.push_back(p[j].y); d.push_back(p[j].z);
					d.push_back(normal.x); d.push_back(normal.y); d.push_back(normal.z);
					d.push_back(uv.x); d.push_back(uv.y);
				}
			}
		}

		TexMesh mesh;
		mesh.count = (int)(d.size() / 8);

		GLuint vbo;
		glGenVertexArrays(1, &mesh.vao);
		glBindVertexArray(mesh.vao);
		glGenBuffers(1, &vbo);
		glBindBuffer(GL_ARRAY_BUFFER, vbo);
		glBufferData(GL_ARRAY_BUFFER, d.size() * sizeof(float), d.data(), GL_STATIC_DRAW);
		glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)0);
		glEnableVertexAttribArray(0);
		glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)(3 * sizeof(float)));
		glEnableVertexAttribArray(1);
		glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)(6 * sizeof(float)));
		glEnableVertexAttribArray(2);

		return mesh;
	}

	//--- M4/스코프가 같이 쓰는 텍스처 아틀라스(obj/Textures_Guns.png) 로드
	GLuint loadTexture(const char* filename)
	{
		int w, h, ch;
		stbi_set_flip_vertically_on_load(true);
		unsigned char* imgData = stbi_load(filename, &w, &h, &ch, 0);
		if (!imgData) {
			printf("텍스처 로드 실패: %s\n", filename);
			return 0;
		}
		GLenum format = GL_RGB;
		if (ch == 4)
			format = GL_RGBA;

		GLuint tex;
		glGenTextures(1, &tex);
		glBindTexture(GL_TEXTURE_2D, tex);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		glTexImage2D(GL_TEXTURE_2D, 0, format, w, h, 0, format, GL_UNSIGNED_BYTE, imgData);
		stbi_image_free(imgData);
		return tex;
	}

	void drawTexPart(Shader* shader, const TexMesh& mesh, const glm::mat4& model)
	{
		shader->setMat4("model", model);
		glBindVertexArray(mesh.vao);
		glDrawArrays(GL_TRIANGLES, 0, mesh.count);
	}

	//====================== 총 모양 / 크기 조절은 여기서 ======================

	//--- 몸통 (가운데가 원점). 총구 위치 계산에 쓰임
	const glm::vec3 BODY_SIZE = glm::vec3(0.09f, 0.12f, 0.26f);   //--- z = -0.13 ~ 0.13
	const float BARREL_LENGTH = 0.55f;
	const float BARREL_START_Z = -BODY_SIZE.z * 0.5f; //--- 몸통 앞면에서 시작

	//--- 총이 화면에서 놓이는 위치 (카메라 기준)
	const glm::vec3 HIP_OFFSET = glm::vec3(0.24f, -0.25f, -0.55f);  //--- 평소: 오른쪽 아래

	//--- M4 본체 크기, 스코프 크기/부착 위치 (총 로컬 좌표 기준, 실제로 보면서 조절할 값)
	const float M4_SCALE = 0.12f;
	const float SCOPE_SCALE = 0.06f;
	const glm::vec3 SCOPE_OFFSET = glm::vec3(0.0f, 0.12f, 0.15f);

	//--- 조준: 눈을 스코프 접안렌즈(모델 안에서 z가 큰 쪽 끝) 바로 앞까지 붙임
	//--- 스코프 모델 자체의 반쪽 길이만큼도 더 떨어져야 접안렌즈 위치와 맞는다 (obj/gun_TAN_LR_Scope_01.obj 기준 z~3.45)
	const float SCOPE_OCULAR_LOCAL_Z = 3.45f;
	const float ADS_EYE_DISTANCE = 0.03f;  //--- 눈~렌즈 거리. 줄일수록 렌즈 구멍이 화면에서 더 크게 보임
	const glm::vec3 ADS_OFFSET = glm::vec3(-SCOPE_OFFSET.x, -SCOPE_OFFSET.y,
		-ADS_EYE_DISTANCE - SCOPE_OFFSET.z - SCOPE_OCULAR_LOCAL_Z * SCOPE_SCALE);

	const float HIP_FOV = 75.0f;
	const float ADS_FOV = 40.0f;            //--- 조준 시 시야각 (작을수록 많이 확대)
	const float HIP_SENSITIVITY = 0.1f;
	const float ADS_SENSITIVITY = 0.035f;   //--- 확대했을 때 마우스가 너무 휙휙 돌지 않게
	const float AIM_SPEED = 8.0f;           //--- 조준 전환 속도 (클수록 빠름)

	const float MAX_SPIN_SPEED = 1440.0f;   //--- 총열 최대 회전 속도 (도/초)
	const float SPIN_ACCEL = 2400.0f;       //--- 회전이 빨라지는 정도
	const float SPIN_DECEL = 900.0f;        //--- 손 떼면 천천히 멈춤

	//====================== 상태 ======================
	float spinSpeed = 0.0f;
	float aim = 0.0f;        //--- 0: 평소, 1: 완전히 조준
	bool scoped = false;     //--- 우클릭으로 켜고 끄는 스코프 모드 (누르고 있는 게 아니라 토글)
	bool rightWasDown = false;

	void drawPart(Shader* shader, const Mesh& mesh, const glm::mat4& model, const glm::vec3& color)
	{
		shader->setMat4("model", model);
		shader->setVec3("objectColor", color);
		shader->setVec3("topColor", color);      //--- 셰이더가 윗면에 topColor를 쓰므로 같은 색으로 (안 하면 벽 윗면 색=검정이 묻음)
		shader->setBool("useTexture", false);
		glBindVertexArray(mesh.vao);
		glDrawArrays(GL_TRIANGLES, 0, mesh.count);
	}

	glm::mat4 TS(const glm::vec3& t, const glm::vec3& s)
	{
		return glm::scale(glm::translate(glm::mat4(1.0f), t), s);
	}
}


void init_gun()
{
	boxMesh = makeBox();

	gunTex = loadTexture("obj/Textures_Guns.png");
	m4Mesh = loadTexturedObj("obj/gun_M4_8.obj");
	scopeMesh = loadTexturedObj("obj/gun_TAN_LR_Scope_01.obj");
}

void update_gun(GLFWwindow* window, Camera* camera, float dt)
{
	bool firing = glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS;
	//--- 총열 회전: 누르면 점점 빨라지고, 떼면 천천히 멈춘다
	if (firing) spinSpeed = fmin(spinSpeed + SPIN_ACCEL * dt, MAX_SPIN_SPEED);
	else        spinSpeed = fmax(spinSpeed - SPIN_DECEL * dt, 0.0f);


	bool rightDown = glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_RIGHT) == GLFW_PRESS;
	if (rightDown && !rightWasDown)
		scoped = !scoped;
	rightWasDown = rightDown;

	//--- 조준 값을 0 <-> 1 사이로 부드럽게 이동
	float target = 0.0f;
	if (scoped)
		target = 1.0f;
	aim += (target - aim) * fmin(AIM_SPEED * dt, 1.0f);

	camera->fov = glm::mix(HIP_FOV, ADS_FOV, aim);
	camera->mouseSensitivity = glm::mix(HIP_SENSITIVITY, ADS_SENSITIVITY, aim);
}




float gun_spin_ratio()
{
	return spinSpeed / MAX_SPIN_SPEED;
}

bool gun_is_scoped()
{
	return scoped;
}

float gun_aim_amount()
{
	return aim;
}



glm::vec3 gun_muzzle_world(const Camera* camera)
{
	//--- draw_gun과 같은 변환으로 총구(총열 앞 끝 가운데)의 월드 좌표를 구한다
	glm::vec3 offset = glm::mix(HIP_OFFSET, ADS_OFFSET, aim);
	glm::mat4 gun = glm::inverse(camera->viewMatrix()) * glm::translate(glm::mat4(1.0f), offset);
	return glm::vec3(gun * glm::vec4(0.0f, 0.0f, BARREL_START_Z - BARREL_LENGTH, 1.0f));
}

void draw_gun(Shader* shader, const Camera* camera)
{
	//--- 총이 벽에 파묻혀 보이지 않게 깊이 버퍼를 비우고 맨 위에 그린다
	glClear(GL_DEPTH_BUFFER_BIT);

	//--- 카메라에 붙어 다니게: (뷰 행렬의 역행렬) = 카메라의 월드 변환
	glm::vec3 offset = glm::mix(HIP_OFFSET, ADS_OFFSET, aim);
	glm::mat4 gun = glm::inverse(camera->viewMatrix()) * glm::translate(glm::mat4(1.0f), offset);

	//--- M4 + 스코프 (텍스처 입힌 obj 모델)
	shader->setBool("useTexture", true);
	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, gunTex);
	shader->setInt("outTexture", 0);

	// 흰색이라서 텍스쳐 색 그대로 나옴
	shader->setVec3("objectColor", glm::vec3(1.0f));

	drawTexPart(shader, m4Mesh, gun * glm::scale(glm::mat4(1.0f), glm::vec3(M4_SCALE)));

	glm::mat4 scopeModel = gun * glm::translate(glm::mat4(1.0f), SCOPE_OFFSET) * glm::scale(glm::mat4(1.0f), glm::vec3(SCOPE_SCALE));
	drawTexPart(shader, scopeMesh, scopeModel);

	shader->setBool("useTexture", false);
}


//====================== 화면 십자 조준선 ======================
//--- 화면 픽셀 좌표(왼쪽 아래 0,0)로 그린다. 가운데는 비워 두고 상하좌우 막대 4개.
//--- 흰 막대 뒤에 검은 테두리를 깔아서 흰 벽/하늘 어디서든 잘 보이게 한다.

namespace {
	const float CROSS_GAP = 6.0f;        //--- 가운데 빈 공간 (픽셀)
	const float CROSS_LENGTH = 16.0f;    //--- 막대 길이
	const float CROSS_THICK = 3.0f;      //--- 막대 두께
	const float CROSS_OUTLINE = 1.0f;    //--- 검은 테두리 두께
	const glm::vec3 CROSS_COLOR = glm::vec3(1.0f, 1.0f, 1.0f);
	const glm::vec3 CROSS_OUTLINE_COLOR = glm::vec3(0.0f, 0.0f, 0.0f);
}

void draw_crosshair(Shader* shader, int screenW, int screenH)
{
	//--- 평소와 스코프 조준 중 모두 표시 (스코프 중심축이 화면 가운데와 일직선이라 그대로 맞음)
	//--- 2D로 그리기: 카메라 없이 화면 픽셀 좌표 그대로
	shader->setMat4("view", glm::mat4(1.0f));
	shader->setMat4("projection", glm::ortho(0.0f, (float)screenW, 0.0f, (float)screenH, -1.0f, 1.0f));
	shader->setInt("unlit", 1);
	glDisable(GL_DEPTH_TEST);

	glm::vec2 c(screenW * 0.5f, screenH * 0.5f);
	float mid = CROSS_GAP + CROSS_LENGTH * 0.5f;  //--- 가운데에서 막대 중심까지
	const glm::vec2 dirs[4] = { {1, 0}, {-1, 0}, {0, 1}, {0, -1} };

	for (int pass = 0; pass < 2; pass++) {  //--- 0: 검은 테두리(조금 크게), 1: 흰 막대
		float grow = (pass == 0) ? CROSS_OUTLINE * 2.0f : 0.0f;
		glm::vec3 color = (pass == 0) ? CROSS_OUTLINE_COLOR : CROSS_COLOR;
		for (const glm::vec2& d : dirs) {
			glm::vec2 center = c + d * mid;
			glm::vec2 size = (d.x != 0.0f) ? glm::vec2(CROSS_LENGTH, CROSS_THICK) : glm::vec2(CROSS_THICK, CROSS_LENGTH);
			size += glm::vec2(grow);
			drawPart(shader, boxMesh, TS(glm::vec3(center, 0.0f), glm::vec3(size, 1.0f)), color);
		}
	}

	glEnable(GL_DEPTH_TEST);
	shader->setInt("unlit", 0);
}
