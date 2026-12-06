#include "c4.h"
#include "Shader.h"
#include "sound.h"

#include <cstdio>
#include <cstring>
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
	const int EXPLOSION_DAMAGE = 70;       //--- 한가운데 피해 (멀수록 줄어듦, 몬스터 최대 체력 100)
	const float FIREBALL_TIME = 0.6f;      //--- 불꽃이 커졌다 사라지는 시간
	const float FIREBALL_SIZE = 6.0f;      //--- 불꽃 최대 반지름
	const int MAX_HUD_ICONS = 10;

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

	//====================== 폭발 불꽃 (구) / HUD 아이콘 (사각형) ======================
	GLuint sphereVao = 0; int sphereCount = 0;
	GLuint quadVao = 0;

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

	void makeQuad() {
		std::vector<float> d = {
			0,0,0, 0,0,1,  1,0,0, 0,0,1,  1,1,0, 0,0,1,
			0,0,0, 0,0,1,  1,1,0, 0,0,1,  0,1,0, 0,0,1,
		};
		quadVao = upload(d);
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
	struct Fireball { glm::vec3 pos; float t; };

	int carried = 0;
	std::vector<Bomb> bombs;
	std::vector<Fireball> fireballs;

	//--- 남은 시간이 줄수록 삑삑 간격이 빨라짐 (0.6초 -> 0.1초)
	float beepInterval(float timeLeft) {
		float k = timeLeft / C4_FUSE_TIME;
		return 0.1f + 0.5f * k;
	}

	void explode(const glm::vec3& p) {
		sound_play("Resources/explosion.wav", 1.0f);
		fireballs.push_back({ p + glm::vec3(0.0f, 0.5f, 0.0f), 0.0f });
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
		sound_play("Resources/c4_place.wav", 0.8f);  //--- 철썩 붙는 소리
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
	fireballs.clear();
	carried = 0;
	loadC4("obj/c4_bomb.obj", "obj/c4_bomb.mtl");
	makeSphere(12, 20);
	makeQuad();
}

void c4_add(int count) { carried += count; }
int c4_count() { return carried; }

bool c4_throw(const glm::vec3& eyePos, const glm::vec3& front)
{
	if (carried <= 0)
		return false;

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

	carried--;
	sound_play("Resources/c4_throw.wav", 0.7f);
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

	for (size_t i = 0; i < fireballs.size();) {
		fireballs[i].t += dt;
		if (fireballs[i].t >= FIREBALL_TIME) { fireballs.erase(fireballs.begin() + i); continue; }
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

	if (fireballs.empty())
		return;

	shader->setInt("unlit", 1);
	for (const Fireball& f : fireballs) {
		float k = f.t / FIREBALL_TIME;                      //--- 0 -> 1
		float r = FIREBALL_SIZE * sinf(3.14159265f * fminf(k * 1.4f, 1.0f));  //--- 빨리 커졌다가 줄어듦
		glm::vec3 col = glm::mix(glm::vec3(1.0f, 0.95f, 0.6f), glm::vec3(0.8f, 0.2f, 0.05f), k);
		glm::mat4 m = glm::translate(glm::mat4(1.0f), f.pos) * glm::scale(glm::mat4(1.0f), glm::vec3(fmaxf(r, 0.01f)));
		shader->setMat4("model", m);
		shader->setVec3("objectColor", col);
		shader->setVec3("topColor", col);
		glBindVertexArray(sphereVao);
		glDrawArrays(GL_TRIANGLES, 0, sphereCount);
	}
	shader->setInt("unlit", 0);
}

void draw_c4_hud(Shader* shader, int screenW, int screenH)
{
	if (carried <= 0)
		return;

	shader->setMat4("view", glm::mat4(1.0f));
	shader->setMat4("projection", glm::ortho(0.0f, (float)screenW, 0.0f, (float)screenH, -1.0f, 1.0f));
	shader->setInt("unlit", 1);
	shader->setBool("useTexture", false);
	glDisable(GL_DEPTH_TEST);

	auto rect = [&](float x, float y, float w, float h, glm::vec3 c) {
		shader->setMat4("model", glm::translate(glm::mat4(1.0f), glm::vec3(x, y, 0.0f)) * glm::scale(glm::mat4(1.0f), glm::vec3(w, h, 1.0f)));
		shader->setVec3("objectColor", c);
		shader->setVec3("topColor", c);
		glBindVertexArray(quadVao);
		glDrawArrays(GL_TRIANGLES, 0, 6);
	};

	//--- 왼쪽 아래에 C4 아이콘을 가진 개수만큼 (본체 + 검은 띠 2줄 + 빨간 LED)
	int n = carried < MAX_HUD_ICONS ? carried : MAX_HUD_ICONS;
	for (int i = 0; i < n; i++) {
		float x = 40.0f + i * 80.0f, y = 40.0f, w = 64.0f, h = 40.0f;
		rect(x - 3, y - 3, w + 6, h + 6, glm::vec3(0.05f));
		rect(x, y, w, h, glm::vec3(0.62f, 0.58f, 0.42f));
		rect(x + w * 0.22f, y, 6, h, glm::vec3(0.08f));
		rect(x + w * 0.70f, y, 6, h, glm::vec3(0.08f));
		rect(x + w * 0.42f, y + h * 0.55f, 10, 10, glm::vec3(0.9f, 0.05f, 0.05f));
	}

	glEnable(GL_DEPTH_TEST);
	shader->setInt("unlit", 0);
}
