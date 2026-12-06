#include "door.h"
#include "Shader.h"
#include "sound.h"
#include "inventory.h"

#include <cmath>
#include <vector>
#include <GL/glew.h>
#include <gl/glm/glm.hpp>
#include <gl/glm/gtc/matrix_transform.hpp>

namespace {
	//====================== 문 조절은 여기서 ======================
	const float DOOR_HEIGHT = 7.5f;       //--- 문 높이 (위는 벽 높이까지 벽으로 막음)
	const float WALL_TOP = 10.0f;         //--- 보이는 벽 꼭대기 (maze.cpp 벽은 가운데가 y=0, 높이 20이라 -10~10)
	const float DOOR_THICK = 1.0f;
	const float INTERACT_DIST = 7.0f;     //--- 문 가운데에서 이 거리 안이면 E로 열 수 있음
	const float OPEN_SPEED = 0.6f;        //--- 초당 열리는 비율 (약 1.7초에 다 열림)
	const float UNLOCK_DELAY = 0.35f;    //--- 열쇠 돌리는 소리 뒤에 올라가기 시작 (door_open.wav와 맞춤)
	const float PASS_HEIGHT = 4.5f;       //--- 문 아래가 이만큼 올라가면 지나갈 수 있음

	const glm::vec3 DOOR_COLOR = glm::vec3(0.42f, 0.26f, 0.12f);
	const glm::vec3 PLANK_COLOR = glm::vec3(0.30f, 0.18f, 0.08f);
	const glm::vec3 IRON_COLOR = glm::vec3(0.22f, 0.22f, 0.24f);
	const glm::vec3 LOCK_COLOR = glm::vec3(1.0f, 0.8f, 0.2f);
	const glm::vec3 WALL_COLOR = glm::vec3(0.85f, 0.85f, 0.85f);   //--- maze.cpp 벽 색과 같게
	const glm::vec3 WALL_TOP_COLOR = glm::vec3(0.0f);

	//--- 문 위치: 보내준 맵 그림의 갈색 문 두 개 (미로 통로를 가로막음)
	//---   center: 문 가운데 (바닥 기준), alongZ: true면 문이 z 방향으로 놓임 (동서로 지나가는 통로를 막음)
	struct Door {
		glm::vec3 center;
		bool alongZ;
		bool unlocked;
		float open;    //--- 0: 닫힘 -> 1: 다 열림
	};
	std::vector<Door> doors;

	const float WAY = 10.0f;  //--- 통로 폭 (maze.cpp WAY_WIDE)

	//--- 문 판의 크기 (가로, 세로는 alongZ에 따라)
	glm::vec3 panelSize(const Door& d) {
		return d.alongZ ? glm::vec3(DOOR_THICK, DOOR_HEIGHT, WAY) : glm::vec3(WAY, DOOR_HEIGHT, DOOR_THICK);
	}
	float doorBottom(const Door& d) { return fmaxf(d.open, 0.0f) * DOOR_HEIGHT; }  //--- 위로 올라가며 열림
	bool blocks(const Door& d) { return doorBottom(d) < PASS_HEIGHT; }

	//--- 큐브 (가운데가 원점인 1x1x1, 위치3 + 법선3)
	GLuint cubeVao = 0;
	void makeCube() {
		const float f[6][3] = { {1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1} };
		std::vector<float> d;
		for (auto& n : f) {
			glm::vec3 N(n[0], n[1], n[2]);
			glm::vec3 U = fabsf(N.y) > 0.5f ? glm::vec3(1, 0, 0) : glm::vec3(0, 1, 0);
			glm::vec3 V = glm::cross(N, U);
			glm::vec3 c = N * 0.5f;
			glm::vec3 p[4] = { c - U * 0.5f - V * 0.5f, c + U * 0.5f - V * 0.5f, c + U * 0.5f + V * 0.5f, c - U * 0.5f + V * 0.5f };
			int idx[6] = { 0, 1, 2, 0, 2, 3 };
			for (int i : idx) d.insert(d.end(), { p[i].x, p[i].y, p[i].z, N.x, N.y, N.z });
		}
		GLuint vbo;
		glGenVertexArrays(1, &cubeVao);
		glBindVertexArray(cubeVao);
		glGenBuffers(1, &vbo);
		glBindBuffer(GL_ARRAY_BUFFER, vbo);
		glBufferData(GL_ARRAY_BUFFER, d.size() * sizeof(float), d.data(), GL_STATIC_DRAW);
		glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)0);
		glEnableVertexAttribArray(0);
		glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)(3 * sizeof(float)));
		glEnableVertexAttribArray(1);
	}

	void box(Shader* s, const glm::vec3& center, const glm::vec3& size, const glm::vec3& color, const glm::vec3& top) {
		s->setMat4("model", glm::translate(glm::mat4(1.0f), center) * glm::scale(glm::mat4(1.0f), size));
		s->setVec3("objectColor", color);
		s->setVec3("topColor", top);
		glDrawArrays(GL_TRIANGLES, 0, 36);
	}

	//--- 닫혀 있는 문 판(지금 높이 기준) 상자 안에서 pos와 가장 가까운 점
	glm::vec3 nearestOnPanel(const Door& d, const glm::vec3& pos) {
		glm::vec3 half = panelSize(d) * 0.5f;
		glm::vec3 c = d.center + glm::vec3(0.0f, doorBottom(d) + DOOR_HEIGHT * 0.5f, 0.0f);
		return glm::clamp(pos, c - half, c + half);
	}
}

void init_doors()
{
	doors.clear();
	doors.push_back({ glm::vec3(-10.0f, 0.0f, -95.0f), true, false, 0.0f });  //--- 위쪽 문: 출구(위 오른쪽)로 가는 길
	doors.push_back({ glm::vec3(40.0f, 0.0f, 95.0f), true, false, 0.0f });    //--- 아래쪽 문: 입구 오른쪽 통로
	if (cubeVao == 0)
		makeCube();
}

void update_doors(float dt)
{
	for (Door& d : doors)
		if (d.unlocked && d.open < 1.0f)
			d.open = fminf(1.0f, d.open + OPEN_SPEED * dt);
}

bool door_interact(const glm::vec3& playerPos)
{
	for (Door& d : doors) {
		if (d.unlocked)
			continue;
		glm::vec2 diff(playerPos.x - d.center.x, playerPos.z - d.center.z);
		if (glm::length(diff) > INTERACT_DIST)
			continue;

		if (inventory_remove(ITEM_KEY)) {
			d.unlocked = true;
			d.open = -UNLOCK_DELAY * OPEN_SPEED;  //--- 열쇠 철컥 소리 동안은 안 움직이다가 올라감
			sound_play("Resources/door_open.wav", 0.9f);
		}
		else {
			sound_play("Resources/door_locked.wav", 0.8f);  //--- 열쇠 없음: 덜컹
		}
		return true;
	}
	return false;
}

bool door_blocked_xz(const glm::vec3& pos, float radius)
{
	for (const Door& d : doors) {
		if (!blocks(d))
			continue;
		glm::vec3 half = panelSize(d) * 0.5f;
		float nx = glm::clamp(pos.x, d.center.x - half.x, d.center.x + half.x);
		float nz = glm::clamp(pos.z, d.center.z - half.z, d.center.z + half.z);
		float dx = pos.x - nx, dz = pos.z - nz;
		if (dx * dx + dz * dz < radius * radius)
			return true;
	}
	return false;
}

bool door_hit_point(const glm::vec3& pos, float radius, glm::vec3& outPoint, glm::vec3& outNormal)
{
	for (const Door& d : doors) {
		if (d.open >= 1.0f)
			continue;
		glm::vec3 nearest = nearestOnPanel(d, pos);
		glm::vec3 diff = pos - nearest;
		float distSq = glm::dot(diff, diff);
		if (distSq < radius * radius) {
			outPoint = nearest;
			float dist = sqrtf(distSq);
			outNormal = dist > 0.0001f ? diff / dist : (d.alongZ ? glm::vec3(1, 0, 0) : glm::vec3(0, 0, 1));
			return true;
		}
	}
	return false;
}

void draw_doors(Shader* shader)
{
	glBindVertexArray(cubeVao);
	for (const Door& d : doors) {
		glm::vec3 size = panelSize(d);
		glm::vec3 across = d.alongZ ? glm::vec3(0, 0, 1) : glm::vec3(1, 0, 0);  //--- 문 가로 방향
		glm::vec3 face = d.alongZ ? glm::vec3(1, 0, 0) : glm::vec3(0, 0, 1);    //--- 문 앞뒤 방향

		//--- 문 위 벽 (문 높이 ~ 벽 높이). 문이 열리면 이 안으로 올라감
		glm::vec3 lintelSize = d.alongZ ? glm::vec3(DOOR_THICK, WALL_TOP - DOOR_HEIGHT, WAY) : glm::vec3(WAY, WALL_TOP - DOOR_HEIGHT, DOOR_THICK);
		box(shader, d.center + glm::vec3(0.0f, (DOOR_HEIGHT + WALL_TOP) * 0.5f, 0.0f), lintelSize, WALL_COLOR, WALL_TOP_COLOR);

		if (d.open >= 1.0f)
			continue;

		float bottom = doorBottom(d);
		float visible = DOOR_HEIGHT - bottom;           //--- 위 벽에 들어가지 않고 보이는 부분
		glm::vec3 base = d.center + glm::vec3(0.0f, bottom, 0.0f);
		glm::vec3 vis = d.alongZ ? glm::vec3(DOOR_THICK, visible, WAY) : glm::vec3(WAY, visible, DOOR_THICK);

		//--- 나무 판
		box(shader, base + glm::vec3(0.0f, visible * 0.5f, 0.0f), vis, DOOR_COLOR, DOOR_COLOR);

		//--- 양면 장식: 세로 나무 줄, 가로 철띠 2줄, 가운데 금색 자물쇠
		for (float side : { 1.0f, -1.0f }) {
			glm::vec3 out = face * side * (DOOR_THICK * 0.5f + 0.03f);
			for (int k = 1; k < 5; k++) {
				float t = -WAY * 0.5f + WAY * k / 5.0f;
				glm::vec3 sz = d.alongZ ? glm::vec3(0.06f, visible, 0.18f) : glm::vec3(0.18f, visible, 0.06f);
				box(shader, base + out + across * t + glm::vec3(0.0f, visible * 0.5f, 0.0f), sz, PLANK_COLOR, PLANK_COLOR);
			}
			for (float h : { 1.5f, 5.5f }) {
				//--- 문과 같이 올라감. 위 벽 안으로 들어간 띠는 안 그림
				glm::vec3 sz = d.alongZ ? glm::vec3(0.1f, 0.5f, WAY) : glm::vec3(WAY, 0.5f, 0.1f);
				glm::vec3 p = base + out + glm::vec3(0.0f, h, 0.0f);
				if (p.y + 0.25f > DOOR_HEIGHT) continue;
				box(shader, p, sz, IRON_COLOR, IRON_COLOR);
			}
			if (!d.unlocked) {
				glm::vec3 sz = d.alongZ ? glm::vec3(0.25f, 1.2f, 1.0f) : glm::vec3(1.0f, 1.2f, 0.25f);
				box(shader, base + out * 1.1f + glm::vec3(0.0f, 3.6f, 0.0f), sz, LOCK_COLOR, LOCK_COLOR);
			}
		}
	}
}
