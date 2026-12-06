#include "portal.h"
#include "Shader.h"

#include <cmath>
#include <vector>
#include <GL/glew.h>
#include <gl/glm/glm.hpp>
#include <gl/glm/gtc/matrix_transform.hpp>

namespace {
	//====================== 포탈 조절은 여기서 ======================
	const float ENTER_RADIUS = 2.5f;     //--- 포탈 가운데에서 이 거리 안에 들어오면 이동
	const float LEAVE_RADIUS = 4.0f;     //--- 도착한 포탈은 이 거리 밖으로 나갔다 와야 다시 탈 수 있음 (바로 되돌아가는 것 막기)
	const float FLOOR_RADIUS = 3.2f;     //--- 바닥에 깔리는 원 크기
	const float SYMBOL_HEIGHT = 4.0f;    //--- 떠 있는 모양(세모/동그라미)의 높이
	const float SPIN_SPEED = 90.0f;      //--- 떠 있는 모양이 도는 속도 (도/초)

	const glm::vec3 TRIANGLE_COLOR = glm::vec3(0.25f, 0.85f, 1.0f);  //--- 세모 짝: 하늘색
	const glm::vec3 CIRCLE_COLOR = glm::vec3(0.35f, 0.45f, 1.0f);    //--- 동그라미 짝: 파란색

	enum Shape { TRIANGLE, CIRCLE };

	//--- 위치: 맵 그림 좌표를 게임 좌표로 바꿔서 칸 가운데에 맞춤 (게임 좌표 = (그림 픽셀 - 285) x 0.4)
	struct Portal {
		glm::vec3 pos;
		int pair;      //--- 짝 포탈 번호
		Shape shape;
	};
	const Portal PORTALS[] = {
		{ glm::vec3(-5.0f, 0.0f, 25.0f),   1, TRIANGLE },  //--- 가운데 세모
		{ glm::vec3(-75.0f, 0.0f, 75.0f),  0, TRIANGLE },  //--- 왼쪽 아래 세모
		{ glm::vec3(-55.0f, 0.0f, -25.0f), 3, CIRCLE },    //--- 왼쪽 위 동그라미
		{ glm::vec3(85.0f, 0.0f, 65.0f),   2, CIRCLE },    //--- 오른쪽 동그라미
	};
	const int PORTAL_COUNT = sizeof(PORTALS) / sizeof(PORTALS[0]);

	int lockedPortal = -1;   //--- 방금 도착한 포탈 (멀어질 때까지 안 탐)
	float timeSec = 0.0f;

	//--- 메시 (위치3 + 법선3)
	struct Mesh { GLuint vao = 0; int count = 0; };
	Mesh discMesh, triangleMesh, coinMesh, cubeMesh;

	void push(std::vector<float>& d, glm::vec3 p, glm::vec3 n) {
		d.insert(d.end(), { p.x, p.y, p.z, n.x, n.y, n.z });
	}

	Mesh upload(const std::vector<float>& d) {
		Mesh m;
		GLuint vbo;
		glGenVertexArrays(1, &m.vao);
		glBindVertexArray(m.vao);
		glGenBuffers(1, &vbo);
		glBindBuffer(GL_ARRAY_BUFFER, vbo);
		glBufferData(GL_ARRAY_BUFFER, d.size() * sizeof(float), d.data(), GL_STATIC_DRAW);
		glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)0);
		glEnableVertexAttribArray(0);
		glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)(3 * sizeof(float)));
		glEnableVertexAttribArray(1);
		m.count = (int)(d.size() / 6);
		return m;
	}

	//--- 세로로 선 납작한 기둥 (옆면 N각형, 앞뒤 두께 thick). N=3이면 세모, N이 크면 동그라미
	Mesh makeFlatPrism(int sides, float thick) {
		std::vector<float> d;
		const float PI = 3.14159265f;
		glm::vec3 front(0, 0, 1);
		for (int i = 0; i < sides; i++) {
			float a0 = PI * 0.5f + 2.0f * PI * i / sides;       //--- 꼭짓점 하나가 위로 오게
			float a1 = PI * 0.5f + 2.0f * PI * (i + 1) / sides;
			glm::vec3 p0(cosf(a0), sinf(a0), 0.0f), p1(cosf(a1), sinf(a1), 0.0f);
			glm::vec3 f(0, 0, thick * 0.5f);
			//--- 앞면, 뒷면
			push(d, f, front); push(d, p0 + f, front); push(d, p1 + f, front);
			push(d, -f, -front); push(d, p1 - f, -front); push(d, p0 - f, -front);
			//--- 옆면
			glm::vec3 n = glm::normalize(glm::vec3((p0 + p1) * 0.5f));
			push(d, p0 + f, n); push(d, p0 - f, n); push(d, p1 - f, n);
			push(d, p0 + f, n); push(d, p1 - f, n); push(d, p1 + f, n);
		}
		return upload(d);
	}

	Mesh makeDisc(int sides) {
		std::vector<float> d;
		const float PI = 3.14159265f;
		glm::vec3 up(0, 1, 0);
		for (int i = 0; i < sides; i++) {
			float a0 = 2.0f * PI * i / sides, a1 = 2.0f * PI * (i + 1) / sides;
			push(d, glm::vec3(0), up);
			push(d, glm::vec3(cosf(a1), 0, sinf(a1)), up);
			push(d, glm::vec3(cosf(a0), 0, sinf(a0)), up);
		}
		return upload(d);
	}

	Mesh makeCube() {
		const float f[6][3] = { {1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1} };
		std::vector<float> d;
		for (auto& n : f) {
			glm::vec3 N(n[0], n[1], n[2]);
			glm::vec3 U = fabsf(N.y) > 0.5f ? glm::vec3(1, 0, 0) : glm::vec3(0, 1, 0);
			glm::vec3 V = glm::cross(N, U);
			glm::vec3 c = N * 0.5f;
			glm::vec3 p[4] = { c - U * 0.5f - V * 0.5f, c + U * 0.5f - V * 0.5f, c + U * 0.5f + V * 0.5f, c - U * 0.5f + V * 0.5f };
			int idx[6] = { 0, 1, 2, 0, 2, 3 };
			for (int i : idx) push(d, p[i], N);
		}
		return upload(d);
	}

	void drawMesh(Shader* s, const Mesh& m, const glm::mat4& model, const glm::vec3& color) {
		s->setMat4("model", model);
		s->setVec3("objectColor", color);
		s->setVec3("topColor", color);
		glBindVertexArray(m.vao);
		glDrawArrays(GL_TRIANGLES, 0, m.count);
	}

	float distXZ(const glm::vec3& a, const glm::vec3& b) {
		return glm::length(glm::vec2(a.x - b.x, a.z - b.z));
	}
}

void init_portals()
{
	lockedPortal = -1;
	timeSec = 0.0f;
	if (discMesh.vao == 0) {
		discMesh = makeDisc(32);
		triangleMesh = makeFlatPrism(3, 0.25f);
		coinMesh = makeFlatPrism(24, 0.25f);
		cubeMesh = makeCube();
	}
}

void update_portals(float dt, glm::vec3& playerPos)
{
	timeSec += dt;

	//--- 방금 도착한 포탈에서 충분히 멀어지면 다시 탈 수 있게
	if (lockedPortal >= 0 && distXZ(playerPos, PORTALS[lockedPortal].pos) > LEAVE_RADIUS)
		lockedPortal = -1;

	for (int i = 0; i < PORTAL_COUNT; i++) {
		if (i == lockedPortal)
			continue;
		if (distXZ(playerPos, PORTALS[i].pos) > ENTER_RADIUS)
			continue;

		//--- 짝 포탈 가운데로 이동 (높이는 그대로: 점프 중이면 점프 높이 유지)
		const Portal& dest = PORTALS[PORTALS[i].pair];
		playerPos.x = dest.pos.x;
		playerPos.z = dest.pos.z;
		lockedPortal = PORTALS[i].pair;
		break;
	}
}

void draw_portals(Shader* shader)
{
	//--- 빛나는 느낌이 나게 조명 계산 없이 색 그대로 그림. 끝나면 원래 unlit 값으로 되돌림
	GLint prevUnlit = 0;
	glGetUniformiv(shader->ID, glGetUniformLocation(shader->ID, "unlit"), &prevUnlit);
	shader->setInt("unlit", 1);

	for (int i = 0; i < PORTAL_COUNT; i++) {
		const Portal& p = PORTALS[i];
		glm::vec3 color = p.shape == TRIANGLE ? TRIANGLE_COLOR : CIRCLE_COLOR;
		float pulse = 0.75f + 0.25f * sinf(timeSec * 3.0f + i);   //--- 밝기가 천천히 커졌다 작아짐
		glm::mat4 base = glm::translate(glm::mat4(1.0f), p.pos);

		//--- 바닥 원 2겹 (바깥은 어둡게, 안쪽은 밝게)
		drawMesh(shader, discMesh, base * glm::translate(glm::mat4(1.0f), glm::vec3(0, 0.03f, 0))
			* glm::scale(glm::mat4(1.0f), glm::vec3(FLOOR_RADIUS, 1, FLOOR_RADIUS)), color * 0.45f);
		drawMesh(shader, discMesh, base * glm::translate(glm::mat4(1.0f), glm::vec3(0, 0.05f, 0))
			* glm::scale(glm::mat4(1.0f), glm::vec3(FLOOR_RADIUS * 0.7f * pulse, 1, FLOOR_RADIUS * 0.7f * pulse)), color);

		//--- 가운데 떠서 도는 모양: 세모 포탈은 세모, 동그라미 포탈은 동그라미
		float bob = 0.3f * sinf(timeSec * 2.0f + i);
		glm::mat4 symbol = base * glm::translate(glm::mat4(1.0f), glm::vec3(0, SYMBOL_HEIGHT + bob, 0))
			* glm::rotate(glm::mat4(1.0f), glm::radians(timeSec * SPIN_SPEED), glm::vec3(0, 1, 0))
			* glm::scale(glm::mat4(1.0f), glm::vec3(1.3f));
		drawMesh(shader, p.shape == TRIANGLE ? triangleMesh : coinMesh, symbol, color * pulse + glm::vec3(0.1f));

		//--- 둘레를 돌며 오르내리는 작은 조각 8개
		for (int k = 0; k < 8; k++) {
			float a = glm::radians(timeSec * 60.0f + k * 45.0f);
			float h = 0.5f + fmodf(timeSec * 1.2f + k * 0.4f, 3.2f);
			glm::vec3 off(cosf(a) * FLOOR_RADIUS * 0.8f, h, sinf(a) * FLOOR_RADIUS * 0.8f);
			drawMesh(shader, cubeMesh, base * glm::translate(glm::mat4(1.0f), off)
				* glm::scale(glm::mat4(1.0f), glm::vec3(0.18f)), color);
		}
	}

	shader->setInt("unlit", prevUnlit);
}
