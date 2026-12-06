#include "c4.h"
#include "Shader.h"
#include "sound.h"

#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <cmath>
#include <string>
#include <vector>
#include <map>
#include <GL/glew.h>
#include <gl/glm/glm.hpp>
#include <gl/glm/gtc/matrix_transform.hpp>

bool maze_blocked_at(const glm::vec3& pos, float radius);                                                   //--- maze.cpp
bool maze_wall_hit_point(const glm::vec3& pos, float radius, glm::vec3& outPoint, glm::vec3& outNormal);    //--- maze.cpp
void monster_explosion(const glm::vec3& center, float radius, int damage);  //--- playmode.cpp
std::vector<glm::vec3> maze_break_walls(const glm::vec3& center, float radius, std::vector<glm::vec3>* outSizes);  //--- maze.cpp
void remove_decals_in_box(const glm::vec3& center, const glm::vec3& half);                                       //--- paint.cpp
int monster_at(const glm::vec3& pos, float radius);                         //--- playmode.cpp: 닿은 몬스터 번호, 없으면 -1
bool monster_position(int index, glm::vec3& outPos);                        //--- playmode.cpp: 살아 있으면 true

namespace {
	//====================== C4 조절은 여기서 ======================
	const float C4_SCALE = 6.0f;           //--- obj가 0.2 크기라 키워서 씀 (붙었을 때 약 1.2 폭)
	const float C4_FUSE_TIME = 3.0f;       //--- 어딘가에 붙은 뒤 몇 초 뒤 터질지
	const float THROW_SPEED = 18.0f;       //--- 바라보는 방향으로 던지는 속도
	const float THROW_UP = 4.0f;           //--- 살짝 위로 띄워서 포물선
	const float THROW_GRAVITY = 20.0f;     //--- 떨어지는 정도 (점프 중력과 같음)
	const float C4_RADIUS = 0.25f;         //--- 벽/몬스터에 닿았는지 볼 때 크기
	const float STEP = 0.2f;               //--- 빨리 날아가도 벽을 뚫지 않게 이 거리씩 나눠서 검사
	const float MONSTER_BODY_RADIUS = 0.6f;//--- 몬스터에 붙을 때 몸 표면까지 거리 (playmode의 충돌 반지름과 같게)
	const float EXPLOSION_RADIUS = 10.0f;  //--- 이 거리 안의 몬스터가 피해를 받음
	const float WALL_BREAK_RADIUS = 2.5f;  //--- 이 거리 안에 닿는 안쪽 벽이 부서짐 (붙은 벽 + 바로 옆 벽)
	const int CHUNKS_PER_WALL = 14;        //--- 부서진 벽 하나당 튀는 벽 조각
	const int EXPLOSION_DAMAGE = 70;       //--- 한가운데 피해 (멀수록 줄어듦, 몬스터 최대 체력 100)
	//--- 폭발 연출 (개수/크기)
	const int FIRE_COUNT = 9;              //--- 불덩어리 (겹쳐서 큰 불꽃)
	const float FIRE_SIZE = 3.2f;          //--- 불덩어리 하나 최대 반지름
	const int SPARK_COUNT = 60;            //--- 사방으로 튀는 불티
	const int DEBRIS_COUNT = 16;           //--- 튀어 오르는 검은 파편
	const int SMOKE_COUNT = 14;            //--- 뒤에 피어오르는 연기
	const float PARTICLE_GRAVITY = 25.0f;
	const float SHAKE_POWER = 0.45f;       //--- 화면 흔들림 세기 (바로 옆에서 터졌을 때)
	const float SHAKE_RANGE = 45.0f;       //--- 이 거리보다 멀면 안 흔들림
	const float SHAKE_TIME = 0.6f;

	//====================== 모델 (재질마다 색이 달라서 재질별로 나눠 그림) ======================
	struct Part { GLuint vao = 0; int vertexCount = 0; glm::vec3 color; bool isLed = false; };
	std::vector<Part> parts;

	std::map<std::string, glm::vec3> loadMtl(const char* path) {
		std::map<std::string, glm::vec3> mtl;
		FILE* f = nullptr;
		fopen_s(&f, path, "r");
		if (!f) return mtl;
		char line[512], name[256] = "";
		while (fgets(line, sizeof(line), f)) {
			float r, g, b;
			if (sscanf_s(line, "newmtl %255s", name, (unsigned)sizeof(name)) == 1) continue;
			if (sscanf_s(line, "Kd %f %f %f", &r, &g, &b) == 3) mtl[name] = glm::vec3(r, g, b);
		}
		fclose(f);
		return mtl;
	}

	GLuint upload(const std::vector<float>& d) {
		GLuint vao, vbo;
		glGenVertexArrays(1, &vao);
		glBindVertexArray(vao);
		glGenBuffers(1, &vbo);
		glBindBuffer(GL_ARRAY_BUFFER, vbo);
		glBufferData(GL_ARRAY_BUFFER, d.size() * sizeof(float), d.data(), GL_STATIC_DRAW);
		glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)0);
		glEnableVertexAttribArray(0);
		glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)(3 * sizeof(float)));
		glEnableVertexAttribArray(1);
		return vao;
	}

	void loadC4(const char* objPath, const char* mtlPath) {
		std::map<std::string, glm::vec3> mtl = loadMtl(mtlPath);
		FILE* f = nullptr;
		fopen_s(&f, objPath, "r");
		if (!f) { printf("C4 모델 로드 실패: %s\n", objPath); return; }

		std::vector<glm::vec3> pos, nor;
		std::map<std::string, std::vector<float>> byMat;  //--- 재질 이름 -> 정점 데이터(위치3 + 법선3)
		std::string cur = "C4_Body";
		char line[512];
		while (fgets(line, sizeof(line), f)) {
			float x, y, z;
			char nm[256];
			if (line[0] == 'v' && line[1] == ' ' && sscanf_s(line + 2, "%f %f %f", &x, &y, &z) == 3) pos.push_back({ x, y, z });
			else if (line[0] == 'v' && line[1] == 'n' && sscanf_s(line + 3, "%f %f %f", &x, &y, &z) == 3) nor.push_back({ x, y, z });
			else if (sscanf_s(line, "usemtl %255s", nm, (unsigned)sizeof(nm)) == 1) cur = nm;
			else if (line[0] == 'f' && line[1] == ' ') {
				std::vector<int> pi, ni;
				char* ctx = nullptr;
				for (char* tok = strtok_s(line + 2, " \r\n", &ctx); tok; tok = strtok_s(nullptr, " \r\n", &ctx)) {
					int p = 0, t = 0, n = 0;
					if (sscanf_s(tok, "%d/%d/%d", &p, &t, &n) != 3) { n = 0; sscanf_s(tok, "%d//%d", &p, &n); }
					pi.push_back(p - 1); ni.push_back(n - 1);
				}
				std::vector<float>& d = byMat[cur];
				for (size_t i = 1; i + 1 < pi.size(); i++) {
					int c[3] = { 0, (int)i, (int)i + 1 };
					glm::vec3 fn = glm::normalize(glm::cross(pos[pi[c[1]]] - pos[pi[c[0]]], pos[pi[c[2]]] - pos[pi[c[0]]]));
					for (int k : c) {
						glm::vec3 p = pos[pi[k]];
						glm::vec3 n = (ni[k] >= 0 && ni[k] < (int)nor.size()) ? nor[ni[k]] : fn;
						d.insert(d.end(), { p.x, p.y, p.z, n.x, n.y, n.z });
					}
				}
			}
		}
		fclose(f);

		for (auto& kv : byMat) {
			Part part;
			part.vao = upload(kv.second);
			part.vertexCount = (int)(kv.second.size() / 6);
			part.color = mtl.count(kv.first) ? mtl[kv.first] : glm::vec3(0.6f);
			part.isLed = (kv.first == "LED_Red");
			parts.push_back(part);
		}
	}

	//====================== 폭발 불꽃 (구) ======================
	GLuint sphereVao = 0; int sphereCount = 0;

	void makeSphere(int stacks, int slices) {
		std::vector<float> d;
		auto P = [&](int i, int j) {
			float th = 3.14159265f * i / stacks, ph = 6.2831853f * j / slices;
			return glm::vec3(sinf(th) * cosf(ph), cosf(th), sinf(th) * sinf(ph));
		};
		for (int i = 0; i < stacks; i++)
			for (int j = 0; j < slices; j++) {
				glm::vec3 a = P(i, j), b = P(i + 1, j), c = P(i + 1, j + 1), e = P(i, j + 1);
				for (glm::vec3 v : { a, b, c, a, c, e }) d.insert(d.end(), { v.x, v.y, v.z, v.x, v.y, v.z });
			}
		sphereCount = (int)(d.size() / 6);
		sphereVao = upload(d);
	}

	//====================== 상태 ======================
	struct Bomb {
		glm::vec3 pos;
		glm::vec3 vel;         //--- 날아가는 중일 때 속도
		glm::vec3 normal;      //--- 붙은 면이 바라보는 방향 (C4 바닥면이 이 반대쪽으로 붙음)
		float yaw;             //--- 던진 방향 (바닥에 붙었을 때 C4가 놓이는 방향)
		float spin;            //--- 날아가면서 빙글빙글 도는 각도
		bool stuck;            //--- 어딘가에 붙었는지
		int monster;           //--- 몬스터에 붙었으면 그 번호 (-1이면 벽/바닥)
		glm::vec3 monsterOffset;  //--- 몬스터 위치 기준으로 붙은 자리 (몬스터가 움직이면 따라감)
		float timer;
		float beepTimer;
	};
	enum PKind { P_FLASH, P_FIRE, P_SPARK, P_DEBRIS, P_SMOKE, P_RING, P_CHUNK };
	struct Particle {
		PKind kind;
		glm::vec3 pos, vel;
		float t, life;      //--- 지난 시간 / 수명
		float size;         //--- 기준 크기 (종류마다 커졌다 작아지는 모양이 다름)
		float delay;        //--- 이 시간 지나야 보이기 시작 (연기는 불 뒤에)
	};
	struct Blast { glm::vec3 pos; float t; };  //--- 화면 흔들림용

	std::vector<Bomb> bombs;
	std::vector<Particle> particles;
	std::vector<Blast> blasts;

	float rnd(float a, float b) { return a + (b - a) * (rand() / (float)RAND_MAX); }
	glm::vec3 rndDir() {
		glm::vec3 d(rnd(-1, 1), rnd(-1, 1), rnd(-1, 1));
		float l = glm::length(d);
		return l > 0.001f ? d / l : glm::vec3(0, 1, 0);
	}

	//--- 남은 시간이 줄수록 삑삑 간격이 빨라짐 (0.6초 -> 0.1초)
	float beepInterval(float timeLeft) {
		float k = timeLeft / C4_FUSE_TIME;
		return 0.1f + 0.5f * k;
	}

	void explode(const glm::vec3& p) {
		sound_play("Resources/explosion.wav", 1.0f);
		glm::vec3 c = p + glm::vec3(0.0f, 0.6f, 0.0f);
		auto add = [](PKind k, glm::vec3 pos, glm::vec3 vel, float life, float size, float delay) {
			particles.push_back({ k, pos, vel, 0.0f, life, size, delay });
		};

		//--- 1) 순간 번쩍 (아주 짧고 큰 흰 빛)
		add(P_FLASH, c, glm::vec3(0.0f), 0.12f, 7.0f, 0.0f);
		//--- 2) 불덩어리 여러 개가 겹치며 부풀어 오름
		for (int i = 0; i < FIRE_COUNT; i++) {
			glm::vec3 d = rndDir();
			d.y = fabsf(d.y) * 0.8f + 0.2f;  //--- 위쪽으로 더 퍼지게
			add(P_FIRE, c + d * rnd(0.2f, 1.2f), d * rnd(2.0f, 6.0f), rnd(0.55f, 0.9f), FIRE_SIZE * rnd(0.6f, 1.0f), rnd(0.0f, 0.08f));
		}
		//--- 3) 불티: 빠르게 사방으로, 바닥에 튕김
		for (int i = 0; i < SPARK_COUNT; i++) {
			glm::vec3 d = rndDir();
			d.y = fabsf(d.y);
			add(P_SPARK, c, d * rnd(12.0f, 32.0f), rnd(0.5f, 1.2f), rnd(0.08f, 0.16f), 0.0f);
		}
		//--- 4) 파편: 무겁게 튀어 올랐다 떨어짐
		for (int i = 0; i < DEBRIS_COUNT; i++) {
			glm::vec3 d = rndDir();
			d.y = fabsf(d.y) + 0.5f;
			add(P_DEBRIS, c, glm::normalize(d) * rnd(8.0f, 15.0f), rnd(1.3f, 2.0f), rnd(0.18f, 0.35f), 0.0f);
		}
		//--- 5) 연기: 불이 꺼질 때쯤 피어올라 천천히 커짐
		for (int i = 0; i < SMOKE_COUNT; i++) {
			glm::vec3 d = rndDir();
			add(P_SMOKE, c + d * rnd(0.3f, 1.8f), glm::vec3(d.x * 1.2f, rnd(1.5f, 3.5f), d.z * 1.2f), rnd(1.8f, 2.8f), rnd(1.4f, 2.4f), rnd(0.15f, 0.4f));
		}
		//--- 6) 바닥 충격파 고리: 피해 범위(EXPLOSION_RADIUS)까지 퍼짐
		add(P_RING, glm::vec3(p.x, 0.05f, p.z), glm::vec3(0.0f), 0.45f, EXPLOSION_RADIUS, 0.0f);

		//--- 7) 벽 부수기: 가까운 안쪽 벽을 없애고 그 자리에서 벽 조각이 튐
		std::vector<glm::vec3> sizes;
		std::vector<glm::vec3> broken = maze_break_walls(p, WALL_BREAK_RADIUS, &sizes);
		for (size_t w = 0; w < broken.size(); w++) {
			remove_decals_in_box(broken[w], sizes[w] * 0.5f);
			for (int i = 0; i < CHUNKS_PER_WALL; i++) {
				//--- 벽 안 아무 곳(보이는 높이 0~8)에서 폭발 반대쪽으로 튐
				glm::vec3 half = sizes[w] * 0.5f;
				glm::vec3 from(broken[w].x + rnd(-half.x, half.x), rnd(0.5f, 8.0f), broken[w].z + rnd(-half.z, half.z));
				glm::vec3 away = from - p;
				away.y = 0.0f;
				away = (glm::length(away) > 0.01f ? glm::normalize(away) : rndDir()) + glm::vec3(rnd(-0.4f, 0.4f), rnd(0.2f, 0.9f), rnd(-0.4f, 0.4f));
				add(P_CHUNK, from, away * rnd(5.0f, 12.0f), rnd(1.4f, 2.2f), rnd(0.3f, 0.7f), 0.0f);
			}
		}

		blasts.push_back({ p, 0.0f });
		monster_explosion(p, EXPLOSION_RADIUS, EXPLOSION_DAMAGE);
	}

	void stick(Bomb& b, const glm::vec3& pos, const glm::vec3& normal, int monster, const glm::vec3& offset) {
		b.pos = pos;
		b.normal = normal;
		b.monster = monster;
		b.monsterOffset = offset;
		b.stuck = true;
		b.vel = glm::vec3(0.0f);
		b.timer = C4_FUSE_TIME;
		b.beepTimer = 0.0f;
	}

	//--- 날아가는 C4를 한 조각(STEP) 움직이고, 몬스터 -> 벽 -> 바닥 순으로 닿았는지 확인
	void flyStep(Bomb& b, float dt) {
		b.vel.y -= THROW_GRAVITY * dt;
		glm::vec3 next = b.pos + b.vel * dt;
		b.spin += 720.0f * dt;

		int m = monster_at(next, C4_RADIUS);
		glm::vec3 mp;
		if (m >= 0 && monster_position(m, mp)) {
			glm::vec3 side = glm::vec3(next.x - mp.x, 0.0f, next.z - mp.z);
			side = (glm::length(side) > 0.001f) ? glm::normalize(side) : -glm::normalize(glm::vec3(b.vel.x, 0.0f, b.vel.z) + glm::vec3(0.0001f));
			float h = glm::clamp(next.y - mp.y, 0.3f, 2.0f);
			glm::vec3 offset = side * MONSTER_BODY_RADIUS + glm::vec3(0.0f, h, 0.0f);
			stick(b, mp + offset, side, m, offset);
			return;
		}

		glm::vec3 hitPoint, hitNormal;
		if (maze_wall_hit_point(next, C4_RADIUS, hitPoint, hitNormal)) {
			stick(b, hitPoint + hitNormal * 0.02f, hitNormal, -1, glm::vec3(0.0f));
			return;
		}

		if (next.y <= 0.0f) {
			next.y = 0.0f;
			stick(b, next, glm::vec3(0.0f, 1.0f, 0.0f), -1, glm::vec3(0.0f));
			return;
		}
		b.pos = next;
	}

	//--- C4의 바닥면(모델 -Y)이 붙은 면에 닿도록 세우는 회전
	glm::mat4 orient(const Bomb& b) {
		glm::vec3 Y = b.normal;
		glm::vec3 X;
		if (fabsf(Y.y) > 0.9f)
			X = glm::vec3(cosf(glm::radians(b.yaw)), 0.0f, -sinf(glm::radians(b.yaw)));  //--- 바닥: 던진 방향으로 놓임
		else
			X = glm::normalize(glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), Y));              //--- 벽/몬스터: 가로로 붙음
		glm::vec3 Z = glm::normalize(glm::cross(X, Y));
		X = glm::cross(Y, Z);
		glm::mat4 r(1.0f);
		r[0] = glm::vec4(X, 0.0f);
		r[1] = glm::vec4(Y, 0.0f);
		r[2] = glm::vec4(Z, 0.0f);
		return r;
	}
}

void init_c4()
{
	parts.clear();
	bombs.clear();
	particles.clear();
	blasts.clear();
	loadC4("obj/c4_bomb.obj", "obj/c4_bomb.mtl");
	makeSphere(12, 20);
}

bool c4_throw(const glm::vec3& eyePos, const glm::vec3& front)
{
	//--- 눈앞에서 출발. 벽에 바짝 붙어 있으면 벽 너머로 나가지 않게 눈 위치에서 출발
	glm::vec3 start = eyePos + front * 0.8f + glm::vec3(0.0f, -0.3f, 0.0f);
	if (maze_blocked_at(start, C4_RADIUS))
		start = eyePos;

	Bomb b{};
	b.pos = start;
	b.vel = front * THROW_SPEED + glm::vec3(0.0f, THROW_UP, 0.0f);
	b.normal = glm::vec3(0.0f, 1.0f, 0.0f);
	b.yaw = glm::degrees(atan2f(front.x, front.z));
	b.stuck = false;
	b.monster = -1;
	b.timer = C4_FUSE_TIME;
	bombs.push_back(b);
	return true;
}

void update_c4(float dt)
{
	for (size_t i = 0; i < bombs.size();) {
		Bomb& b = bombs[i];

		if (!b.stuck) {
			//--- 날아가는 중: 빨라도 벽을 뚫지 않게 잘게 나눠서 이동 (붙기 전에는 타이머가 안 감)
			float dist = glm::length(b.vel) * dt;
			int n = (int)ceilf(dist / STEP);
			if (n < 1) n = 1;
			for (int k = 0; k < n && !b.stuck; k++)
				flyStep(b, dt / n);
			i++;
			continue;
		}

		//--- 몬스터에 붙어 있으면 몬스터를 따라감. 몬스터가 죽으면 그 자리에서 바닥으로 떨어뜨림
		if (b.monster >= 0) {
			glm::vec3 mp;
			if (monster_position(b.monster, mp)) {
				b.pos = mp + b.monsterOffset;
			}
			else {
				b.monster = -1;
				b.pos.y = 0.0f;
				b.normal = glm::vec3(0.0f, 1.0f, 0.0f);
			}
		}

		b.timer -= dt;
		b.beepTimer -= dt;
		if (b.beepTimer <= 0.0f && b.timer > 0.0f) {
			sound_play("Resources/c4_beep.wav", 0.5f);
			b.beepTimer = beepInterval(b.timer);
		}
		if (b.timer <= 0.0f) {
			glm::vec3 p = b.pos;
			bombs.erase(bombs.begin() + i);
			explode(p);
			continue;
		}
		i++;
	}

	for (size_t i = 0; i < particles.size();) {
		Particle& q = particles[i];
		if (q.delay > 0.0f) { q.delay -= dt; i++; continue; }
		q.t += dt;
		if (q.t >= q.life) { particles.erase(particles.begin() + i); continue; }

		switch (q.kind) {
		case P_SPARK:
		case P_DEBRIS:
		case P_CHUNK:
			q.vel.y -= PARTICLE_GRAVITY * dt;
			q.pos += q.vel * dt;
			if (q.pos.y < q.size) {  //--- 바닥에 튕김
				q.pos.y = q.size;
				q.vel.y = fabsf(q.vel.y) * 0.3f;
				q.vel.x *= 0.6f; q.vel.z *= 0.6f;
			}
			break;
		case P_FIRE:
		case P_SMOKE:
			q.pos += q.vel * dt;
			q.vel *= (1.0f - fminf(2.5f * dt, 1.0f));      //--- 공기 저항으로 점점 느려짐
			if (q.kind == P_SMOKE) q.vel.y += 0.8f * dt;   //--- 연기는 계속 조금씩 올라감
			break;
		default:
			break;
		}
		i++;
	}

	for (size_t i = 0; i < blasts.size();) {
		blasts[i].t += dt;
		if (blasts[i].t >= SHAKE_TIME) { blasts.erase(blasts.begin() + i); continue; }
		i++;
	}
}

void c4_draw_model(Shader* shader, const glm::mat4& model, bool ledOn)
{
	shader->setMat4("model", model * glm::scale(glm::mat4(1.0f), glm::vec3(C4_SCALE)));
	for (const Part& p : parts) {
		glm::vec3 c = p.color;
		if (p.isLed && !ledOn) c *= 0.2f;
		shader->setVec3("objectColor", c);
		shader->setVec3("topColor", c);
		glBindVertexArray(p.vao);
		glDrawArrays(GL_TRIANGLES, 0, p.vertexCount);
	}
}

void draw_c4_world(Shader* shader)
{
	for (const Bomb& b : bombs) {
		if (!b.stuck) {
			//--- 날아가는 중: 빙글빙글 돌면서 (모델 가운데를 축으로)
			glm::mat4 m = glm::translate(glm::mat4(1.0f), b.pos)
				* glm::rotate(glm::mat4(1.0f), glm::radians(b.yaw), glm::vec3(0.0f, 1.0f, 0.0f))
				* glm::rotate(glm::mat4(1.0f), glm::radians(b.spin), glm::vec3(1.0f, 0.0f, 0.0f))
				* glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, -0.06f * C4_SCALE, 0.0f));
			c4_draw_model(shader, m, false);
			continue;
		}
		glm::mat4 m = glm::translate(glm::mat4(1.0f), b.pos) * orient(b);
		//--- LED는 삑 소리에 맞춰 깜빡임 (삑 직후 잠깐 켜짐)
		bool led = b.beepTimer > beepInterval(b.timer) * 0.5f;
		c4_draw_model(shader, m, led);
	}

	if (particles.empty())
		return;

	//--- 불 색: 흰색 -> 노랑 -> 주황 -> 검붉은색
	auto fireColor = [](float k) {
		if (k < 0.15f) return glm::mix(glm::vec3(1.0f, 1.0f, 0.85f), glm::vec3(1.0f, 0.85f, 0.3f), k / 0.15f);
		if (k < 0.5f)  return glm::mix(glm::vec3(1.0f, 0.85f, 0.3f), glm::vec3(1.0f, 0.4f, 0.05f), (k - 0.15f) / 0.35f);
		return glm::mix(glm::vec3(1.0f, 0.4f, 0.05f), glm::vec3(0.35f, 0.07f, 0.02f), (k - 0.5f) / 0.5f);
	};

	glBindVertexArray(sphereVao);
	for (const Particle& q : particles) {
		if (q.delay > 0.0f)
			continue;
		float k = q.t / q.life;  //--- 0 -> 1
		glm::vec3 scale(1.0f), col(1.0f);
		bool unlit = true;

		switch (q.kind) {
		case P_FLASH:
			scale = glm::vec3(q.size * (0.6f + 0.4f * k) * (1.0f - k));
			col = glm::vec3(1.0f, 1.0f, 0.9f);
			break;
		case P_FIRE: {
			float grow = fminf(k / 0.2f, 1.0f);                     //--- 처음 20%에 확 부풀고
			float shrink = k < 0.5f ? 1.0f : 1.0f - (k - 0.5f) / 0.5f;  //--- 후반에 쪼그라듦
			scale = glm::vec3(q.size * (0.3f + 0.7f * grow) * shrink);
			col = fireColor(k);
			break;
		}
		case P_SPARK:
			scale = glm::vec3(q.size * (1.0f - k));
			col = glm::mix(glm::vec3(1.0f, 0.95f, 0.5f), glm::vec3(1.0f, 0.35f, 0.05f), k);
			break;
		case P_DEBRIS:
			scale = glm::vec3(q.size * (k < 0.8f ? 1.0f : (1.0f - k) / 0.2f));
			col = glm::vec3(0.12f, 0.1f, 0.09f);
			unlit = false;
			break;
		case P_CHUNK:  //--- 벽 조각: 벽 색 (maze.cpp WALL_COLOR)
			scale = glm::vec3(q.size * (k < 0.8f ? 1.0f : (1.0f - k) / 0.2f));
			col = glm::vec3(0.85f, 0.85f, 0.85f);
			unlit = false;
			break;
		case P_SMOKE: {
			float grow = 0.5f + 0.9f * fminf(k / 0.6f, 1.0f);
			float fade = k < 0.75f ? 1.0f : (1.0f - k) / 0.25f;
			scale = glm::vec3(q.size * grow * fade);
			col = glm::mix(glm::vec3(0.18f, 0.16f, 0.15f), glm::vec3(0.42f, 0.41f, 0.4f), k);
			unlit = false;
			break;
		}
		case P_RING: {
			float r = q.size * (1.0f - (1.0f - k) * (1.0f - k));    //--- 빠르게 퍼졌다가 느려짐
			scale = glm::vec3(r, 0.08f * (1.0f - k) + 0.01f, r);     //--- 납작한 원판
			col = glm::mix(glm::vec3(1.0f, 0.75f, 0.35f), glm::vec3(0.45f, 0.15f, 0.05f), k);
			break;
		}
		}

		if (scale.x < 0.005f)
			continue;
		shader->setInt("unlit", unlit ? 1 : 0);
		shader->setMat4("model", glm::translate(glm::mat4(1.0f), q.pos) * glm::scale(glm::mat4(1.0f), scale));
		shader->setVec3("objectColor", col);
		shader->setVec3("topColor", col);
		glDrawArrays(GL_TRIANGLES, 0, sphereCount);
	}
	shader->setInt("unlit", 0);
}

glm::mat4 c4_camera_shake(const glm::vec3& cameraPos)
{
	float amp = 0.0f;
	for (const Blast& b : blasts) {
		float d = glm::length(b.pos - cameraPos);
		if (d >= SHAKE_RANGE) continue;
		float a = SHAKE_POWER * (1.0f - d / SHAKE_RANGE) * (1.0f - b.t / SHAKE_TIME);
		if (a > amp) amp = a;
	}
	if (amp <= 0.0f)
		return glm::mat4(1.0f);
	//--- 매 프레임 조금씩 다른 방향으로 흔들기 (위치 + 살짝 기울기)
	glm::vec3 off(rnd(-amp, amp), rnd(-amp, amp), rnd(-amp, amp) * 0.3f);
	return glm::rotate(glm::mat4(1.0f), glm::radians(rnd(-amp, amp) * 3.0f), glm::vec3(0.0f, 0.0f, 1.0f))
		* glm::translate(glm::mat4(1.0f), off);
}

