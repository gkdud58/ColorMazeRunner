#include "bullet.h"
#include "Shader.h"
#include "Camera.h"
#include "gun.h"
#include "palette.h"
#include "paint.h"
#include "sound.h"

#include <cmath>
#include <cstdlib>
#include <vector>
#include <GL/glew.h>
#include <GL/glfw3.h>
#include <gl/glm/glm.hpp>
#include <gl/glm/gtc/matrix_transform.hpp>

bool maze_blocked_at(const glm::vec3& pos, float radius);  //--- maze.cpp
bool maze_wall_hit_point(const glm::vec3& pos, float radius, glm::vec3& outPoint, glm::vec3& outNormal);  //--- maze.cpp

bool monster_hit(const glm::vec3& pos, float radius, int paintColorIndex);

namespace {
	//====================== 총알 조절은 여기서 ======================
	const float BULLET_RADIUS = 0.09f;     //--- 물감 공 크기
	const float BULLET_SPEED = 60.0f;      //--- 초당 이동 거리
	const float BULLET_GRAVITY = 6.0f;     //--- 아래로 떨어지는 정도 (0이면 일직선)
	const float BULLET_LIFE = 3.0f;        //--- 몇 초 뒤 사라질지
	const float FIRE_RATE = 14.0f;         //--- 누르고 있을 때 초당 발사 수 (누르는 순간 첫 발은 바로 나감)
	const float SPREAD = 0.012f;           //--- 탄 퍼짐 (0이면 전부 정확히 조준선으로)
	const float AIM_DISTANCE = 60.0f;      //--- 조준선이 가리키는 지점까지 거리 (총구에서 이쪽으로 쏨)
	const float STEP = 0.08f;              //--- 벽 뚫림 방지: 한 번에 이 거리씩 나눠서 충돌 검사 (총알 반지름의 2배보다 좁아야 틈 없이 다 걸림)
	const int MAX_BULLETS = 400;

	//====================== 상태 ======================
	struct Bullet {
		glm::vec3 pos;
		glm::vec3 vel;
		glm::vec3 color;
		
		// 보색
		int colorIndex;

		float life;
	};

	std::vector<Bullet> bullets;
	float fireTimer = 1.0f;  //--- 1 이상이 되면 한 발 발사 (처음부터 1이라 첫 클릭에 바로 나감)

	GLuint sphereVao = 0, sphereVbo = 0;
	int sphereCount = 0;

	float randRange(float a, float b)
	{
		return a + (b - a) * (rand() / (float)RAND_MAX);
	}

	//--- 공 메시 (반지름 1). 위도/경도로 나눈 구, 위치+법선
	void makeSphere(int stacks, int slices)
	{
		std::vector<float> d;
		auto pt = [](float th, float ph) {
			return glm::vec3(sin(th) * cos(ph), cos(th), sin(th) * sin(ph));
		};
		auto push = [&d](const glm::vec3& p) {
			d.push_back(p.x); d.push_back(p.y); d.push_back(p.z);
			d.push_back(p.x); d.push_back(p.y); d.push_back(p.z);  //--- 구는 위치 = 법선
		};
		const float PI = 3.14159265f;
		for (int i = 0; i < stacks; i++) {
			float t0 = PI * i / stacks, t1 = PI * (i + 1) / stacks;
			for (int j = 0; j < slices; j++) {
				float p0 = 2 * PI * j / slices, p1 = 2 * PI * (j + 1) / slices;
				glm::vec3 a = pt(t0, p0), b = pt(t0, p1), c = pt(t1, p1), e = pt(t1, p0);
				push(a); push(b); push(c);
				push(a); push(c); push(e);
			}
		}
		sphereCount = (int)(d.size() / 6);

		glGenVertexArrays(1, &sphereVao);
		glBindVertexArray(sphereVao);
		glGenBuffers(1, &sphereVbo);
		glBindBuffer(GL_ARRAY_BUFFER, sphereVbo);
		glBufferData(GL_ARRAY_BUFFER, d.size() * sizeof(float), d.data(), GL_STATIC_DRAW);
		glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)0);
		glEnableVertexAttribArray(0);
		glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)(3 * sizeof(float)));
		glEnableVertexAttribArray(1);
	}

	//--- 이 위치에서 총알이 무언가에 닿았는지 (바닥 또는 벽)
	bool hitsSomething(const glm::vec3& p)
	{
		if (p.y - BULLET_RADIUS <= 0.0f)  //--- 바닥 (y = 0)
			return true;
		return maze_blocked_at(p, BULLET_RADIUS);
	}

	//--- from -> to 구간을 STEP씩 나눠 검사. 중간에 닿으면 true.
	//--- outHitPos를 주면 실제로 처음 닿은 지점을 채워줌 (to는 한 프레임 끝 지점이라 벽을 넘어간 곳일 수 있어서)
	bool sweepHits(const glm::vec3& from, const glm::vec3& to, glm::vec3* outHitPos = nullptr)
	{
		glm::vec3 delta = to - from;
		float len = glm::length(delta);
		int steps = (int)ceil(len / STEP);
		if (steps < 1) steps = 1;
		for (int s = 1; s <= steps; s++) {
			glm::vec3 p = from + delta * (s / (float)steps);
			if (hitsSomething(p)) {
				if (outHitPos)
					*outHitPos = p;
				return true;
			}
		}
		return false;
	}

	void fireOne(const Camera* camera)
	{
		glm::vec3 muzzle = gun_muzzle_world(camera);

		//--- 눈과 총구 사이에 벽이 있으면(벽에 바짝 붙어서 쏨) 총알이 벽 너머로 나가지 않게 막는다
		if (sweepHits(camera->position, muzzle))
			return;

		//--- 총구에서 "조준선이 가리키는 먼 지점"을 향해 쏜다 -> 총이 오른쪽 아래에 있어도 조준선으로 날아감
		glm::vec3 target = camera->position + camera->front() * AIM_DISTANCE;
		glm::vec3 dir = glm::normalize(target - muzzle);
		dir = glm::normalize(dir + glm::vec3(randRange(-SPREAD, SPREAD), randRange(-SPREAD, SPREAD), randRange(-SPREAD, SPREAD)));

		if ((int)bullets.size() >= MAX_BULLETS)
			bullets.erase(bullets.begin());  //--- 너무 많으면 가장 오래된 것부터 지움

		// 보색 판정 추가
		bullets.push_back({ muzzle, dir * BULLET_SPEED, get_paint_color(), get_paint_index(), BULLET_LIFE });
		sound_play("Resources/shot.wav", 0.6f);
	}
}


void init_bullets()
{
	makeSphere(8, 12);
}

void update_bullets(GLFWwindow* window, const Camera* camera, float dt)
{
	//--- 발사: 좌클릭을 누르는 순간 바로 한 발, 누르고 있으면 FIRE_RATE로 연사. 팔레트(F)를 여는 중에는 쏘지 않음
	bool trigger = glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS;
	if (trigger && !is_palette_open()) {
		fireTimer += dt * FIRE_RATE;
		while (fireTimer >= 1.0f) {
			fireOne(camera);
			fireTimer -= 1.0f;
		}
	}
	else {
		fireTimer = 1.0f; 
	}

	// 이동 + 충돌
	for (size_t i = 0; i < bullets.size(); ) {
		Bullet& b = bullets[i];
		b.vel.y -= BULLET_GRAVITY * dt;
		glm::vec3 next = b.pos + b.vel * dt;
		b.life -= dt;
		
		// 몬스터
		if (monster_hit(next, BULLET_RADIUS, b.colorIndex)) {
			bullets[i] = bullets.back();
			bullets.pop_back();
			continue;
		}

		glm::vec3 hitPos = next;
		bool blocked = sweepHits(b.pos, next, &hitPos);
		if (b.life <= 0.0f || blocked) {
			glm::vec3 hitPoint, hitNormal;
			// 벽
			if (blocked && maze_wall_hit_point(hitPos, BULLET_RADIUS, hitPoint, hitNormal)) {
				spawn_decal(hitPoint, hitNormal, b.color);
			}
			// 바닥
			else if (blocked && hitPos.y - BULLET_RADIUS <= 0.0f) {
				spawn_decal(glm::vec3(hitPos.x, 0.0f, hitPos.z), glm::vec3(0.0f, 1.0f, 0.0f), b.color);
			}
			bullets[i] = bullets.back();
			bullets.pop_back();
			continue;
		}

		b.pos = next;
		i++;
	}
}

void draw_bullets(Shader* shader)
{
	if (bullets.empty())
		return;

	shader->setBool("useTexture", false);
	shader->setInt("unlit", 1);
	glBindVertexArray(sphereVao);

	for (const Bullet& b : bullets) {
		glm::mat4 model = glm::translate(glm::mat4(1.0f), b.pos) * glm::scale(glm::mat4(1.0f), glm::vec3(BULLET_RADIUS));
		
		shader->setMat4("model", model);
		shader->setVec3("objectColor", b.color);
		shader->setVec3("topColor", b.color);

		glDrawArrays(GL_TRIANGLES, 0, sphereCount);
	}
	shader->setInt("unlit", 0);
}

int bullet_count()
{
	return (int)bullets.size();
}
