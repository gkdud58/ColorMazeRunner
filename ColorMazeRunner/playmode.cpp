#include <vector>
#include <cstdlib>
#include <ctime>
#include <GL/glew.h>
#include <GL/glfw3.h>
#include <gl/glm/glm.hpp>
#include <gl/glm/gtc/matrix_transform.hpp>

#include "Shader.h"
#include "Camera.h"
#include "gun.h"
#include "palette.h"
#include "bullet.h"
#include "paint.h"
#include "c4.h"
#include "inventory.h"
#include "door.h"
#include "portal.h"
#include "ending.h"
#include "sound.h"
#include <cmath>

#include "scope.h"

#include "playmode.h"


void init_maze();
void draw_maze(Shader* shader);
bool maze_is_blocked(const glm::vec3& pos);
bool maze_next_step(const glm::vec3& from, const glm::vec3& to, glm::vec3& outNext);

void init_item();
void update_item(float dt);
void item_interact(const glm::vec3& playerPos);
void draw_item(Shader* shader);
void draw_title_sign(Shader* shader);
void draw_press_prompt(Shader* shader);
void draw_player_head(Shader* shader, const glm::vec3& playerPos);
void draw_monster_head(Shader* shader, const glm::vec3& monsterPos);
void draw_textured_items(Shader* shader);

void init_enemy();

void init_zombie_texture(const char* textureFile, GLuint& outTexture);
void init_criper_texture(const char* textureFile, GLuint& outTexture);
void init_enderman_texture(const char* textureFile, GLuint& outTexture);

void bind_texture(Shader* shader, GLuint texture);

void draw_zombie_textured(Shader* shader, glm::vec3 worldPos, float facingDeg);
void draw_criper_textured(Shader* shader, glm::vec3 worldPos, float facingDeg);
void draw_enderman_textured(Shader* shader, glm::vec3 worldPos, float facingDeg);

extern GLint width, height;  //--- main.cpp에서 만듦 (윈도우 프레임버퍼 크기)

namespace {
	Shader* floorShader = nullptr;
	Shader* enemyTexShader = nullptr;
	Shader* fogShader = nullptr;  //--- 미니맵 방문 마스크를 곱해서 보여주는 용도
	Camera* camera = nullptr;

	bool bigMapOpen = false;  //--- Tab을 누르고 있는 동안 미니맵을 화면 중앙에 크게 펼침

	//--- 미니맵 안개(아직 안 가본 곳은 검게) 관련 =====================
	GLuint maskFbo = 0, maskTex = 0;
	GLuint fogQuadVao = 0, fogQuadVbo = 0;
	GLuint revealVao = 0, revealVbo = 0;
	int revealVertCount = 0;
	const int MASK_RES = 256;                //--- 방문 마스크 텍스처 해상도
	const float MASK_WORLD_HALF = 110.0f;    //--- 미니맵 top_proj 범위와 맞춤 (-110~110)
	const float MASK_REVEAL_RADIUS = 5.0f;   //--- 플레이어 기준 xz 5,5 원 안이 밝혀짐
	const float LANTERN_REVEAL_SIZE = 30.0f; //--- 조명 아이템: 쓴 자리 기준 xz 30x30 네모가 미니맵에서 밝혀짐
	std::vector<glm::vec3> pendingReveals;   //--- 조명을 쓴 자리 (다음 마스크 갱신 때 한 번 그리고 비움)
	GLuint revealSquareVao = 0, revealSquareVbo = 0;  //--- xz -1~1 네모 (조명 아이템용)

	// 플레이어 카메라 y축
	const float PLAYER_EYE_HEIGHT = 3.5f;

	const glm::vec3 lightPos = glm::vec3(0.0f, 15.0f, 10.0f);
	const glm::vec3 lightColor = glm::vec3(0.8f, 0.8f, 0.8f);

	//--- 타이틀씬: 시작하면 "Color Maze" 사인 앞에 카메라가 고정(직각투영)되어 있다가,
	//--- 아무 키나 누르면(= Start) 바로 실제 시작 위치로 옮기고 원근투영으로 바뀜
	enum IntroState { INTRO_WAIT, INTRO_DONE };
	IntroState introState = INTRO_WAIT;
	glm::vec3 introCamPos;   //--- 타이틀씬에서 고정된 카메라 위치. Start 눌러도 여기서 그대로 시작함
	float introCamYaw = 0.0f;

	//--- 죽었을 때: 조작 막고 하늘을 보면서 빙글 도는 연출을 잠깐 보여준 뒤 스폰 위치로 되돌림
	bool dying = false;
	float deathTimer = 0.0f;
	const float DEATH_ANIM_TIME = 1.6f;
	const float DEATH_SPIN_SPEED = 260.0f;  //--- yaw 회전 속도 (도/초)
	const float DEATH_PITCH_SPEED = 90.0f;  //--- pitch가 하늘(89도)로 올라가는 속도 (도/초)

	GLuint zombieTex, steveTex, rakkoTex, endermanTex, criperTex, snowmanTex, mikuTex;

	enum MonsterType { MONSTER_ZOMBIE, MONSTER_CRIPER, MONSTER_ENDERMAN };

	const int MONSTER_MAX_HP = 15;      //--- 보색으로 몇 번 맞아야 죽는지

	struct Monster {
		MonsterType type;
		GLuint texture;
		glm::vec3 pos;
		int colorIndex;   //--- 이 몬스터 고유 물감 색 (팔레트 인덱스 0~7)
		int hp;

		glm::vec3 homePos;      //--- 배회할 때 기준이 되는 자기 출발 위치
		glm::vec3 wanderTarget; //--- 지금 걸어가고 있는 배회 목표 지점
		bool chasing = false;   //--- 플레이어를 한 번이라도 봤으면 true, 이후로는 계속 따라다님
		float facingDeg = 180.0f;  //--- 지금 걷고 있는 방향으로 모델을 돌려서 보여줌
		bool stationary = false;  //--- true면 AI 없이 그 자리에 가만히 있음 (연습용 허수아비)
		float respawnTimer = 0.0f;  //--- 허수아비가 죽은 뒤 흐른 시간 (일정 시간 지나면 되살아남)

		float attackCooldown = 0.0f;   //--- 좀비/엔더맨: 다음 공격까지 남은 시간
		float fuseTimer = 0.0f;        //--- 크리퍼: 플레이어 근처에서 서 있은 시간 (터지기까지)
		SoundHandle fuseSoundHandle;   //--- 크리퍼: 번쩍거리는 중 나는 소리 (취소되면 끊어야 함)
		float zombieSoundTimer = 0.0f; //--- 좀비: 다음 zombie_sound까지 남은 시간
		bool hitSoundPlayed = false;   //--- 엔더맨: enderman_sound를 이미 냈는지 (처음 맞았을 때 한 번만)
		
	};

	std::vector<Monster> monsters;

	float fog_density = 0.85f;

	int randomColorIndex() {
		return rand() % get_palette_color_count();
	}

	void init_monsters() {
		srand((unsigned int)time(nullptr));
		monsters.clear();
		//--- 허수아비 색 고정: -x -> +x 순서로 초록(2) 보라(4) 빨(5) 주(0) 노(1) 초(2) 파(3)
		monsters.push_back({ MONSTER_ZOMBIE,snowmanTex, glm::vec3(0.0f, 0.0f, 108.0f), 0, MONSTER_MAX_HP });    // 주황
		monsters.push_back({ MONSTER_ZOMBIE,zombieTex, glm::vec3(5.0f, 0.0f, 108.0f), 1, MONSTER_MAX_HP });     // 노랑
		monsters.push_back({ MONSTER_ZOMBIE,steveTex, glm::vec3(-5.0f, 0.0f, 108.0f), 5, MONSTER_MAX_HP });     // 빨강
		monsters.push_back({ MONSTER_ZOMBIE,rakkoTex, glm::vec3(10.0f, 0.0f, 108.0f), 2, MONSTER_MAX_HP });     // 초록
		monsters.push_back({ MONSTER_ENDERMAN, endermanTex, glm::vec3(-10.0f, 0.0f, 108.0f), 4, MONSTER_MAX_HP }); // 보라
		monsters.push_back({ MONSTER_CRIPER,criperTex,glm::vec3(-15.0f, 0.0f, 108.0f), 2, MONSTER_MAX_HP });    // 초록
		monsters.push_back({ MONSTER_ZOMBIE,mikuTex, glm::vec3(15.0f, 0.0f, 108.0f), 3, MONSTER_MAX_HP });      // 파랑

		// 허수아비
		for (size_t i = 0; i < monsters.size(); i++)
			monsters[i].stationary = true;

		// 1구간
		monsters.push_back({ MONSTER_ZOMBIE,zombieTex, glm::vec3(-80.0f, 0.0f, 95.0f), randomColorIndex(), MONSTER_MAX_HP });
		monsters.push_back({ MONSTER_ZOMBIE,zombieTex, glm::vec3(-50.0f, 0.0f, 65.0f), randomColorIndex(), MONSTER_MAX_HP });
		monsters.push_back({ MONSTER_ZOMBIE,zombieTex, glm::vec3(-50.0f, 0.0f, 45.0f), randomColorIndex(), MONSTER_MAX_HP });
		monsters.push_back({ MONSTER_ZOMBIE,zombieTex, glm::vec3(-95.0f, 0.0f, 25.0f), randomColorIndex(), MONSTER_MAX_HP });
		// 1구간 아이템 앞/ 크리퍼1, 좀비3
		monsters.push_back({ MONSTER_CRIPER,criperTex, glm::vec3(-45.0f, 0.0f, 0.0f), randomColorIndex(), MONSTER_MAX_HP });
		monsters.push_back({ MONSTER_ZOMBIE,zombieTex, glm::vec3(-43.0f, 0.0f, 1.0f), randomColorIndex(), MONSTER_MAX_HP });
		monsters.push_back({ MONSTER_ZOMBIE,zombieTex, glm::vec3(-47.0f, 0.0f, 1.0f), randomColorIndex(), MONSTER_MAX_HP });
		monsters.push_back({ MONSTER_ZOMBIE,zombieTex, glm::vec3(-45.0f, 0.0f, 3.0f), randomColorIndex(), MONSTER_MAX_HP });
		monsters.push_back({ MONSTER_ZOMBIE,zombieTex, glm::vec3(-65.0f, 0.0f, 25.0f), randomColorIndex(), MONSTER_MAX_HP });
		monsters.push_back({ MONSTER_ZOMBIE,zombieTex, glm::vec3(-15.0f, 0.0f, -15.0f), randomColorIndex(), MONSTER_MAX_HP });
		monsters.push_back({ MONSTER_ZOMBIE,zombieTex, glm::vec3(-5.0f, 0.0f, -45.0f), randomColorIndex(), MONSTER_MAX_HP });
		
		// 2구간
		monsters.push_back({ MONSTER_ZOMBIE,zombieTex, glm::vec3(-5.0f, 0.0f, 50.0f), randomColorIndex(), MONSTER_MAX_HP });
		// 크리퍼2, 좀비3
		monsters.push_back({ MONSTER_CRIPER,criperTex, glm::vec3(14.0f, 0.0f, 24.0f), randomColorIndex(), MONSTER_MAX_HP });
		monsters.push_back({ MONSTER_CRIPER,criperTex, glm::vec3(17.0f, 0.0f, 26.0f), randomColorIndex(), MONSTER_MAX_HP });
		monsters.push_back({ MONSTER_ZOMBIE,zombieTex, glm::vec3(13.0f, 0.0f, 27.0f), randomColorIndex(), MONSTER_MAX_HP });
		monsters.push_back({ MONSTER_ZOMBIE,zombieTex, glm::vec3(16.0f, 0.0f, 23.0f), randomColorIndex(), MONSTER_MAX_HP });
		monsters.push_back({ MONSTER_ZOMBIE,zombieTex, glm::vec3(18.0f, 0.0f, 25.0f), randomColorIndex(), MONSTER_MAX_HP });
		// 문앞
		monsters.push_back({ MONSTER_ZOMBIE,zombieTex, glm::vec3(25.0f, 0.0f, 95.0f), randomColorIndex(), MONSTER_MAX_HP });
		
		// 3구간
		monsters.push_back({ MONSTER_ZOMBIE,zombieTex, glm::vec3(94.0f, 0.0f, 24.0f), randomColorIndex(), MONSTER_MAX_HP });
		monsters.push_back({ MONSTER_ZOMBIE,zombieTex, glm::vec3(96.0f, 0.0f, 26.0f), randomColorIndex(), MONSTER_MAX_HP });
		// 좀비2 엔더맨1
		monsters.push_back({ MONSTER_ZOMBIE,zombieTex, glm::vec3(43.0f, 0.0f, 9.0f), randomColorIndex(), MONSTER_MAX_HP });
		monsters.push_back({ MONSTER_ZOMBIE,zombieTex, glm::vec3(47.0f, 0.0f, 9.0f), randomColorIndex(), MONSTER_MAX_HP });
		monsters.push_back({ MONSTER_ENDERMAN,endermanTex, glm::vec3(45.0f, 0.0f, 12.0f), randomColorIndex(), MONSTER_MAX_HP });
		monsters.push_back({ MONSTER_ZOMBIE,zombieTex, glm::vec3(14.0f, 0.0f, -46.0f), randomColorIndex(), MONSTER_MAX_HP });
		monsters.push_back({ MONSTER_ZOMBIE,zombieTex, glm::vec3(16.0f, 0.0f, -44.0f), randomColorIndex(), MONSTER_MAX_HP });

		// 좀비1, 엔더맨1, 크리퍼2
		monsters.push_back({ MONSTER_ZOMBIE,zombieTex, glm::vec3(33.0f, 0.0f, -35.0f), randomColorIndex(), MONSTER_MAX_HP });
		monsters.push_back({ MONSTER_ENDERMAN,endermanTex, glm::vec3(37.0f, 0.0f, -35.0f), randomColorIndex(), MONSTER_MAX_HP });
		monsters.push_back({ MONSTER_CRIPER,criperTex, glm::vec3(35.0f, 0.0f, -33.0f), randomColorIndex(), MONSTER_MAX_HP });
		monsters.push_back({ MONSTER_CRIPER,criperTex, glm::vec3(35.0f, 0.0f, -37.0f), randomColorIndex(), MONSTER_MAX_HP });
		// 좀비1, 엔더맨1
		monsters.push_back({ MONSTER_ZOMBIE,zombieTex, glm::vec3(63.0f, 0.0f, -25.0f), randomColorIndex(), MONSTER_MAX_HP });
		monsters.push_back({ MONSTER_ENDERMAN,endermanTex, glm::vec3(67.0f, 0.0f, -25.0f), randomColorIndex(), MONSTER_MAX_HP });
		// 엔더맨3
		monsters.push_back({ MONSTER_ENDERMAN,endermanTex, glm::vec3(53.0f, 0.0f, -53.0f), randomColorIndex(), MONSTER_MAX_HP });
		monsters.push_back({ MONSTER_ENDERMAN,endermanTex, glm::vec3(55.0f, 0.0f, -55.0f), randomColorIndex(), MONSTER_MAX_HP });
		monsters.push_back({ MONSTER_ENDERMAN,endermanTex, glm::vec3(57.0f, 0.0f, -57.0f), randomColorIndex(), MONSTER_MAX_HP });

		// 좀비1, 엔더맨1
		monsters.push_back({ MONSTER_ZOMBIE,zombieTex, glm::vec3(-85.0f, 0.0f, -75.0f), randomColorIndex(), MONSTER_MAX_HP });
		monsters.push_back({ MONSTER_ENDERMAN,endermanTex, glm::vec3(-83.0f, 0.0f, -73.0f), randomColorIndex(), MONSTER_MAX_HP });
		// 좀비1, 엔더맨1
		monsters.push_back({ MONSTER_ZOMBIE,zombieTex, glm::vec3(-70.0f, 0.0f, -95.0f), randomColorIndex(), MONSTER_MAX_HP });
		monsters.push_back({ MONSTER_ENDERMAN,endermanTex, glm::vec3(-68.0f, 0.0f, -93.0f), randomColorIndex(), MONSTER_MAX_HP });

		// 좀비2 엔더맨2, 크리퍼1
		monsters.push_back({ MONSTER_ZOMBIE,zombieTex, glm::vec3(-57.0f, 0.0f, -53.0f), randomColorIndex(), MONSTER_MAX_HP });
		monsters.push_back({ MONSTER_ZOMBIE,zombieTex, glm::vec3(-53.0f, 0.0f, -57.0f), randomColorIndex(), MONSTER_MAX_HP });
		monsters.push_back({ MONSTER_ENDERMAN,endermanTex, glm::vec3(-55.0f, 0.0f, -53.0f), randomColorIndex(), MONSTER_MAX_HP });
		monsters.push_back({ MONSTER_ENDERMAN,endermanTex, glm::vec3(-55.0f, 0.0f, -57.0f), randomColorIndex(), MONSTER_MAX_HP });
		monsters.push_back({ MONSTER_CRIPER,criperTex, glm::vec3(-55.0f, 0.0f, -55.0f), randomColorIndex(), MONSTER_MAX_HP });
		// 엔더맨2, 크리퍼2
		monsters.push_back({ MONSTER_ENDERMAN,endermanTex, glm::vec3(-87.0f, 0.0f, -13.0f), randomColorIndex(), MONSTER_MAX_HP });
		monsters.push_back({ MONSTER_ENDERMAN,endermanTex, glm::vec3(-83.0f, 0.0f, -13.0f), randomColorIndex(), MONSTER_MAX_HP });
		monsters.push_back({ MONSTER_CRIPER,criperTex, glm::vec3(-87.0f, 0.0f, -17.0f), randomColorIndex(), MONSTER_MAX_HP });
		monsters.push_back({ MONSTER_CRIPER,criperTex, glm::vec3(-83.0f, 0.0f, -17.0f), randomColorIndex(), MONSTER_MAX_HP });

		// 4구간 = 몬스터 없음

		for (Monster& m : monsters) {
			m.homePos = m.pos;
			m.wanderTarget = m.pos;
			m.chasing = false;
			m.zombieSoundTimer = 1.0f + 4.0f * (rand() / (float)RAND_MAX);  //--- 다 같이 동시에 안 울도록 시작 시점을 조금씩 다르게
		}
	}

	// 몬스터 AI
	const float MONSTER_WANDER_RANGE = 10.0f;  //--- 플레이어를 못 봤을 때, 출발 위치 기준 xz축으로 이 범위 안에서만 돌아다님
	const float MONSTER_WANDER_SPEED = 4.0f;
	const float MONSTER_CHASE_SPEED = 3.0f;
	const float MONSTER_VIEW_DISTANCE = 25.0f;  //--- 이 거리 안이고 벽에 안 가려야 플레이어를 봄
	const float MONSTER_REACH_DIST = 1.0f;      //--- 배회 목표 지점에 도착했다고 볼 거리
	const float LOS_STEP = 0.5f;                //--- 시야 검사: 이 거리씩 나눠서 벽에 걸리는지 봄
	const float MONSTER_COLLIDE_RADIUS = 0.6f;

	const float MONSTER_ATTACK_RANGE = 1.8f;      //--- 좀비/엔더맨이 이 거리 안이면 때림
	const float MONSTER_ATTACK_COOLDOWN = 1.0f;   //--- 한 번 때리고 다시 때리기까지 걸리는 시간(초)
	const int MONSTER_ATTACK_DAMAGE = 5;          //--- 한 번 맞으면 깎이는 플레이어 체력

	const float CREEPER_EXPLODE_RANGE = 5.0f;     //--- 이 거리까지 다가오면 멈춰서 터질 준비(퓨즈)를 시작함
	const float CREEPER_FUSE_TIME = 1.2f;         //--- 퓨즈가 다 타면(초) 터짐
	const float CREEPER_EXPLOSION_RADIUS = 7.0f;  //--- 이 안에 플레이어가 있으면 폭발 피해를 입음
	const int CREEPER_EXPLOSION_DAMAGE = 35;
	const float CREEPER_FLASH_SPEED = 12.0f;      //--- 퓨즈 중 하얗게 깜빡거리는 속도
	const float CREEPER_EXPLOSION_SOUND_SPEED = 1.6f;  //--- creeper_explosion.mp3가 너무 느리게 들려서 빠르게 재생

	const float ZOMBIE_SOUND_RANGE = 20.0f;       //--- 이 거리 안이면 zombie_sound가 들림
	const float ZOMBIE_SOUND_MIN_GAP = 3.0f;
	const float ZOMBIE_SOUND_MAX_GAP = 7.0f;

	const int PLAYER_MAX_HP = 100;
	int playerHp = PLAYER_MAX_HP;

	void damage_player(int amount) {
		if (amount > 0 && playerHp > 0)
			sound_play("Resources/player_hurt.mp3", 0.9f);  //--- 플레이어가 맞았을 때 (좀비/엔더맨 공격, 크리퍼 폭발)
		playerHp -= amount;
		if (playerHp <= 0 && !dying) {
			//--- 인벤토리/몬스터 등 다른 상태는 그대로 두고, 하늘 보며 도는 연출 후 스폰 위치로 되돌림
			dying = true;
			deathTimer = 0.0f;
		}
		if (playerHp < 0)
			playerHp = 0;
	}

	//--- 죽어서 하늘 보며 빙글 도는 연출 중이면 true. 연출이 끝나면 스폰 위치로 되돌리고 false를 반환
	bool update_player_death(float dt) {
		if (!dying)
			return false;

		deathTimer += dt;
		camera->pitch += DEATH_PITCH_SPEED * dt;  //--- 하늘(89도)을 보도록 위로 꺾임
		if (camera->pitch > 89.0f)
			camera->pitch = 89.0f;
		camera->yaw += DEATH_SPIN_SPEED * dt;     //--- 빙글빙글 회전

		if (deathTimer >= DEATH_ANIM_TIME) {
			dying = false;
			playerHp = PLAYER_MAX_HP;
			camera->position = introCamPos;
			camera->yaw = introCamYaw;
			camera->pitch = 0.0f;
		}
		return true;
	}

	float randRangeMonster(float a, float b) {
		return a + (b - a) * (rand() / (float)RAND_MAX);
	}

	//--- from에서 to까지 직선으로 가는 동안 벽에 가리는 곳이 있으면 못 보는 것 (양 끝은 검사 안 함)
	bool has_line_of_sight(const glm::vec3& from, const glm::vec3& to) {
		glm::vec3 delta = to - from;
		float len = glm::length(glm::vec2(delta.x, delta.z));
		int steps = (int)ceil(len / LOS_STEP);
		if (steps < 1) steps = 1;
		for (int s = 1; s < steps; s++) {
			glm::vec3 p = from + delta * (s / (float)steps);
			if (maze_is_blocked(p))
				return false;
		}
		return true;
	}

	bool monster_sees_player(const glm::vec3& monsterPos) {
		glm::vec3 toPlayer = camera->position - monsterPos;
		float dist = glm::length(glm::vec2(toPlayer.x, toPlayer.z));
		if (dist > MONSTER_VIEW_DISTANCE)
			return false;
		return has_line_of_sight(monsterPos, camera->position);
	}

	void pick_new_wander_target(Monster& m) {
		float ox = randRangeMonster(-MONSTER_WANDER_RANGE, MONSTER_WANDER_RANGE);
		float oz = randRangeMonster(-MONSTER_WANDER_RANGE, MONSTER_WANDER_RANGE);
		m.wanderTarget = m.homePos + glm::vec3(ox, 0.0f, oz);
	}

	//--- candidatePos에서 다른 몬스터와 겹치는지 (자기 자신은 빼고 검사)
	bool monster_overlaps_others(const Monster& self, const glm::vec3& candidatePos) {
		float minDist = MONSTER_COLLIDE_RADIUS * 2.0f;
		for (const Monster& other : monsters) {
			if (&other == &self || other.hp <= 0)
				continue;
			float dx = candidatePos.x - other.pos.x;
			float dz = candidatePos.z - other.pos.z;
			if (dx * dx + dz * dz < minDist * minDist)
				return true;
		}
		return false;
	}

	//--- 크리퍼가 터질 때 하얀 원 여러 개가 빌보드(항상 카메라를 보는 사각형)로 퍼지는 연출 =====
	struct ExplosionParticle { glm::vec3 pos, vel; float t, life, size; };
	std::vector<ExplosionParticle> explosionParticles;

	GLuint explosionCircleVao = 0, explosionCircleVbo = 0;
	int explosionCircleVertCount = 0;

	const int EXPLOSION_PARTICLE_COUNT = 10;
	const float EXPLOSION_PARTICLE_LIFE = 0.5f;     //--- 이 시간(초) 동안 작아지며 사라짐
	const float EXPLOSION_PARTICLE_SIZE = 1.0f;     //--- 처음 반지름
	const float EXPLOSION_PARTICLE_SPEED_MIN = 3.0f;
	const float EXPLOSION_PARTICLE_SPEED_MAX = 8.0f;

	//--- 로컬 XY 평면에 있는 원판 하나 (billboard로 세워서 카메라를 보게 함)
	void init_explosion_particles() {
		const int SEGMENTS = 16;
		std::vector<float> d;
		auto pushVert = [&d](float x, float y) {
			d.push_back(x); d.push_back(y); d.push_back(0.0f);
			d.push_back(0.0f); d.push_back(0.0f); d.push_back(1.0f);
			};
		const float PI = 3.14159265f;
		for (int i = 0; i < SEGMENTS; i++) {
			float a0 = 2.0f * PI * i / SEGMENTS;
			float a1 = 2.0f * PI * (i + 1) / SEGMENTS;
			pushVert(0.0f, 0.0f);
			pushVert(cos(a0), sin(a0));
			pushVert(cos(a1), sin(a1));
		}
		explosionCircleVertCount = (int)(d.size() / 6);

		glGenVertexArrays(1, &explosionCircleVao);
		glBindVertexArray(explosionCircleVao);
		glGenBuffers(1, &explosionCircleVbo);
		glBindBuffer(GL_ARRAY_BUFFER, explosionCircleVbo);
		glBufferData(GL_ARRAY_BUFFER, d.size() * sizeof(float), d.data(), GL_STATIC_DRAW);
		glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)0);
		glEnableVertexAttribArray(0);
		glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)(3 * sizeof(float)));
		glEnableVertexAttribArray(1);
	}

	void spawn_creeper_explosion(const glm::vec3& center) {
		glm::vec3 c = center + glm::vec3(0.0f, 1.5f, 0.0f);
		for (int i = 0; i < EXPLOSION_PARTICLE_COUNT; i++) {
			float ang = randRangeMonster(0.0f, 6.2831853f);
			glm::vec3 dir = glm::normalize(glm::vec3(cosf(ang), randRangeMonster(0.2f, 1.0f), sinf(ang)));
			float speed = randRangeMonster(EXPLOSION_PARTICLE_SPEED_MIN, EXPLOSION_PARTICLE_SPEED_MAX);
			float life = EXPLOSION_PARTICLE_LIFE * randRangeMonster(0.7f, 1.3f);
			float size = EXPLOSION_PARTICLE_SIZE * randRangeMonster(0.7f, 1.3f);
			explosionParticles.push_back({ c, dir * speed, 0.0f, life, size });
		}
	}

	void update_explosion_particles(float dt) {
		for (size_t i = 0; i < explosionParticles.size();) {
			ExplosionParticle& p = explosionParticles[i];
			p.t += dt;
			if (p.t >= p.life) {
				explosionParticles.erase(explosionParticles.begin() + i);
				continue;
			}
			p.pos += p.vel * dt;
			p.vel *= (1.0f - fminf(3.0f * dt, 1.0f));  //--- 점점 느려짐
			i++;
		}
	}

	void draw_explosion_particles(Shader* shader) {
		if (explosionParticles.empty())
			return;

		shader->setBool("unlit", true);
		glm::vec3 right = camera->right();
		glm::vec3 up(0.0f, 1.0f, 0.0f);

		glBindVertexArray(explosionCircleVao);
		for (const ExplosionParticle& p : explosionParticles) {
			float k = p.t / p.life;
			float r = p.size * (1.0f - k);  //--- 시간이 지날수록 작아지며 사라짐
			if (r < 0.01f)
				continue;

			glm::mat4 model(1.0f);
			model[0] = glm::vec4(right * r, 0.0f);
			model[1] = glm::vec4(up * r, 0.0f);
			model[2] = glm::vec4(glm::cross(right, up), 0.0f);
			model[3] = glm::vec4(p.pos, 1.0f);

			shader->setMat4("model", model);
			shader->setVec3("objectColor", glm::vec3(1.0f));
			shader->setVec3("topColor", glm::vec3(1.0f));
			glDrawArrays(GL_TRIANGLES, 0, explosionCircleVertCount);
		}
		shader->setBool("unlit", false);
	}

	//--- 플레이어를 봤으면 계속 쫓아오고, 못 봤으면 자기 출발 위치 주변을 랜덤하게 돌아다님
	const float DUMMY_RESPAWN_TIME = 5.0f;  //--- 허수아비는 죽은 뒤 이만큼 지나면 다시 살아남

	void update_monster_ai(float dt) {
		for (Monster& m : monsters) {
			if (m.hp <= 0) {
				if (m.stationary) {
					m.respawnTimer += dt;
					if (m.respawnTimer >= DUMMY_RESPAWN_TIME) {
						m.hp = MONSTER_MAX_HP;
						m.pos = m.homePos;
						m.hitSoundPlayed = false;
						m.attackCooldown = 0.0f;
						m.respawnTimer = 0.0f;
					}
				}
				continue;
			}

			if (m.attackCooldown > 0.0f)
				m.attackCooldown -= dt;

			glm::vec3 toPlayerFlat = camera->position - m.pos;
			toPlayerFlat.y = 0.0f;
			float distToPlayer = glm::length(toPlayerFlat);

			//--- 좀비는 맞았든 안 맞았든, 근처에 플레이어가 있으면 계속 소리를 냄
			if (m.type == MONSTER_ZOMBIE && distToPlayer <= ZOMBIE_SOUND_RANGE) {
				m.zombieSoundTimer -= dt;
				if (m.zombieSoundTimer <= 0.0f) {
					sound_play("Resources/zombie_sound.mp3", 0.6f);
					m.zombieSoundTimer = randRangeMonster(ZOMBIE_SOUND_MIN_GAP, ZOMBIE_SOUND_MAX_GAP);
				}
			}

			if (m.stationary)
				continue;  //--- 연습용 허수아비는 소리만 내고 쫓아오거나 때리거나 터지진 않음

			if (!m.chasing && monster_sees_player(m.pos))
				m.chasing = true;

			//--- 크리퍼: 마인크래프트처럼 플레이어 근처에 서면 멈춰서 터질 준비를 함
			if (m.type == MONSTER_CRIPER) {
				if (m.chasing && distToPlayer <= CREEPER_EXPLODE_RANGE) {
					if (distToPlayer > 0.001f) {
						glm::vec3 dir = toPlayerFlat / distToPlayer;
						m.facingDeg = glm::degrees(atan2(-dir.x, -dir.z));
					}
					bool justStartedFuse = m.fuseTimer <= 0.0f;
					m.fuseTimer += dt;
					if (justStartedFuse)  //--- 번쩍거리기 시작하는 순간부터 소리가 남 (앞부분: 준비, 뒷부분: 터지는 소리)
						m.fuseSoundHandle = sound_play_handle("Resources/creeper_explosion.mp3", 1.0f, CREEPER_EXPLOSION_SOUND_SPEED);
					if (m.fuseTimer >= CREEPER_FUSE_TIME) {
						spawn_creeper_explosion(m.pos);
						if (distToPlayer <= CREEPER_EXPLOSION_RADIUS)
							damage_player(CREEPER_EXPLOSION_DAMAGE);
						m.hp = 0;  //--- 터지고 나면 죽음
					}
					continue;
				}
				if (m.fuseTimer > 0.0f)  //--- 터지기 전에 범위를 벗어나서 취소되면, 소리도 "터지는" 부분까지 가기 전에 끊음
					sound_stop(m.fuseSoundHandle);
				m.fuseTimer = 0.0f;  //--- 범위 밖으로 나가면 퓨즈 취소 (마인크래프트처럼)
			}

			glm::vec3 target = m.wanderTarget;
			if (m.chasing) {
				glm::vec3 nextStep;
				//--- 직선으로 안 가고, 미로 벽을 아는 BFS 경로의 다음 칸을 향해 감 (벽에 막히면 돌아감)
				target = maze_next_step(m.pos, camera->position, nextStep) ? nextStep : camera->position;
			}

			glm::vec3 toTarget = target - m.pos;
			toTarget.y = 0.0f;
			float dist = glm::length(toTarget);

			if (!m.chasing && dist < MONSTER_REACH_DIST) {
				pick_new_wander_target(m);
				continue;
			}

			if (dist < 0.001f)
				continue;

			glm::vec3 dir = toTarget / dist;
			m.facingDeg = glm::degrees(atan2(-dir.x, -dir.z));  //--- 걸어가는 방향으로 모델을 돌림

			//--- 좀비/엔더맨: 플레이어한테 붙으면 다가가는 대신 때림 (경로상 다음 칸이 아니라 실제 플레이어까지 거리로 판정)
			if (m.chasing && (m.type == MONSTER_ZOMBIE || m.type == MONSTER_ENDERMAN) && distToPlayer <= MONSTER_ATTACK_RANGE) {
				if (m.attackCooldown <= 0.0f) {
					damage_player(MONSTER_ATTACK_DAMAGE);
					sound_play("Resources/monster_hit_sound.mp3", 0.8f);
					m.attackCooldown = MONSTER_ATTACK_COOLDOWN;
				}
				continue;
			}

			float speed = m.chasing ? MONSTER_CHASE_SPEED : MONSTER_WANDER_SPEED;
			glm::vec3 newPos = m.pos + dir * speed * dt;

			if (!maze_is_blocked(newPos) && !monster_overlaps_others(m, newPos))
				m.pos = newPos;
			else if (!m.chasing)
				pick_new_wander_target(m);  //--- 배회 중 못 가는 곳이면 다른 목표를 다시 고름
		}
	}

	void draw_monsters(Shader* shader, bool flatColor = false) {
		int flatColorMode = 0;
		if (flatColor)
			flatColorMode = 1;
		shader->setInt("flatColorMode", flatColorMode);
		for (const Monster& m : monsters) {
			if (m.hp <= 0)
				continue;

			//--- 크리퍼가 터지기 전(퓨즈 중)이면 하얗게 깜빡거림
			bool flashWhite = m.type == MONSTER_CRIPER && m.fuseTimer > 0.0f
				&& sinf((float)glfwGetTime() * CREEPER_FLASH_SPEED) > 0.0f;

			bind_texture(shader, m.texture);
			shader->setVec3("tintColor", flashWhite ? glm::vec3(1.0f) : get_palette_color(m.colorIndex));
			shader->setVec3("compColor", get_palette_color(get_complementary_index(m.colorIndex)));
			switch (m.type) {
			case MONSTER_ZOMBIE:
				draw_zombie_textured(shader, m.pos, m.facingDeg);
				break;
			case MONSTER_CRIPER:
				draw_criper_textured(shader, m.pos, m.facingDeg);
				break;
			case MONSTER_ENDERMAN:
				draw_enderman_textured(shader, m.pos, m.facingDeg);
				break;
			}
		}
	}

	//--- 미니맵용: 죽지 않은 몬스터만 머리 마커로 표시
	void draw_monster_heads(Shader* shader) {
		for (const Monster& m : monsters) {
			if (m.hp <= 0)
				continue;
			draw_monster_head(shader, m.pos);
		}
	}

	//--- 미니맵 안개: 방문 마스크(texture)는 한 번 밝아지면 계속 밝게 남아있음 =====================
	void init_minimap_mask() {
		glGenTextures(1, &maskTex);
		glBindTexture(GL_TEXTURE_2D, maskTex);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, MASK_RES, MASK_RES, 0, GL_RED, GL_UNSIGNED_BYTE, nullptr);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

		glGenFramebuffers(1, &maskFbo);
		glBindFramebuffer(GL_FRAMEBUFFER, maskFbo);
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, maskTex, 0);

		glViewport(0, 0, MASK_RES, MASK_RES);
		glClearColor(0.0f, 0.0f, 0.0f, 1.0f);  //--- 처음엔 전부 안 가본 곳 (검정)
		glClear(GL_COLOR_BUFFER_BIT);

		glBindFramebuffer(GL_FRAMEBUFFER, 0);

		//--- 화면 전체(-1~1)를 덮는 사각형. 마스크 텍스처를 그대로 곱해서 보여줄 때 씀
		float d[] = {
			-1.0f, -1.0f, 0.0f, 0.0f,
			 1.0f, -1.0f, 1.0f, 0.0f,
			 1.0f,  1.0f, 1.0f, 1.0f,
			-1.0f, -1.0f, 0.0f, 0.0f,
			 1.0f,  1.0f, 1.0f, 1.0f,
			-1.0f,  1.0f, 0.0f, 1.0f,
		};
		glGenVertexArrays(1, &fogQuadVao);
		glBindVertexArray(fogQuadVao);
		glGenBuffers(1, &fogQuadVbo);
		glBindBuffer(GL_ARRAY_BUFFER, fogQuadVbo);
		glBufferData(GL_ARRAY_BUFFER, sizeof(d), d, GL_STATIC_DRAW);
		glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)0);
		glEnableVertexAttribArray(0);
		glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)(2 * sizeof(float)));
		glEnableVertexAttribArray(1);

		//--- 플레이어 주변을 밝히는 데 쓰는 원판 (xz 평면, 반지름 1짜리를 나중에 스케일로 키움)
		const int REVEAL_SEGMENTS = 24;
		std::vector<float> rd;
		auto pushRevealVert = [&rd](float x, float z) {
			rd.push_back(x); rd.push_back(0.0f); rd.push_back(z);
			rd.push_back(0.0f); rd.push_back(1.0f); rd.push_back(0.0f);  //--- unlit이라 법선은 안 씀
			};
		const float PI = 3.14159265f;
		for (int i = 0; i < REVEAL_SEGMENTS; i++) {
			float a0 = 2.0f * PI * i / REVEAL_SEGMENTS;
			float a1 = 2.0f * PI * (i + 1) / REVEAL_SEGMENTS;
			pushRevealVert(0.0f, 0.0f);
			pushRevealVert(cos(a0), sin(a0));
			pushRevealVert(cos(a1), sin(a1));
		}
		revealVertCount = (int)(rd.size() / 6);

		glGenVertexArrays(1, &revealVao);
		glBindVertexArray(revealVao);
		glGenBuffers(1, &revealVbo);
		glBindBuffer(GL_ARRAY_BUFFER, revealVbo);
		glBufferData(GL_ARRAY_BUFFER, rd.size() * sizeof(float), rd.data(), GL_STATIC_DRAW);
		glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)0);
		glEnableVertexAttribArray(0);
		glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)(3 * sizeof(float)));
		glEnableVertexAttribArray(1);

		//--- 조명 아이템으로 밝히는 네모 (xz 평면 -1~1, 나중에 스케일로 키움)
		float sq[] = {
			-1.0f, 0.0f, -1.0f, 0.0f, 1.0f, 0.0f,
			 1.0f, 0.0f, -1.0f, 0.0f, 1.0f, 0.0f,
			 1.0f, 0.0f,  1.0f, 0.0f, 1.0f, 0.0f,
			-1.0f, 0.0f, -1.0f, 0.0f, 1.0f, 0.0f,
			 1.0f, 0.0f,  1.0f, 0.0f, 1.0f, 0.0f,
			-1.0f, 0.0f,  1.0f, 0.0f, 1.0f, 0.0f,
		};
		glGenVertexArrays(1, &revealSquareVao);
		glBindVertexArray(revealSquareVao);
		glGenBuffers(1, &revealSquareVbo);
		glBindBuffer(GL_ARRAY_BUFFER, revealSquareVbo);
		glBufferData(GL_ARRAY_BUFFER, sizeof(sq), sq, GL_STATIC_DRAW);
		glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)0);
		glEnableVertexAttribArray(0);
		glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)(3 * sizeof(float)));
		glEnableVertexAttribArray(1);
	}

	//--- 플레이어 주변을 마스크에 덧그림. 지운 적이 없어서(GL_MAX) 한 번 밝아진 곳은 계속 밝음
	void update_minimap_mask() {
		GLint prevViewport[4];
		glGetIntegerv(GL_VIEWPORT, prevViewport);

		glBindFramebuffer(GL_FRAMEBUFFER, maskFbo);
		glViewport(0, 0, MASK_RES, MASK_RES);

		glm::mat4 maskView = glm::lookAt(glm::vec3(0.0f, 150.0f, 0.0f), glm::vec3(0.0f, 0.0f, 0.0f), glm::vec3(0.0f, 0.0f, -1.0f));
		glm::mat4 maskProj = glm::ortho(-MASK_WORLD_HALF, MASK_WORLD_HALF, -MASK_WORLD_HALF, MASK_WORLD_HALF, 0.1f, 300.0f);

		floorShader->use();
		floorShader->setMat4("view", maskView);
		floorShader->setMat4("projection", maskProj);
		floorShader->setInt("unlit", 1);

		glDisable(GL_DEPTH_TEST);
		glEnable(GL_BLEND);
		glBlendEquation(GL_MAX);  //--- 어두워지는 일 없이, 밝아지기만 함
		glBlendFunc(GL_ONE, GL_ONE);

		glm::mat4 revealModel = glm::translate(glm::mat4(1.0f), camera->position)
			* glm::scale(glm::mat4(1.0f), glm::vec3(MASK_REVEAL_RADIUS, 1.0f, MASK_REVEAL_RADIUS));
		floorShader->setMat4("model", revealModel);
		floorShader->setVec3("objectColor", glm::vec3(1.0f));
		floorShader->setVec3("topColor", glm::vec3(1.0f));
		glBindVertexArray(revealVao);
		glDrawArrays(GL_TRIANGLES, 0, revealVertCount);

		//--- 조명 아이템을 쓴 자리: 30x30 네모를 밝힘 (한 번 그리면 마스크에 계속 남음)
		glBindVertexArray(revealSquareVao);
		for (const glm::vec3& c : pendingReveals) {
			float half = LANTERN_REVEAL_SIZE * 0.5f;
			floorShader->setMat4("model", glm::translate(glm::mat4(1.0f), glm::vec3(c.x, 0.0f, c.z))
				* glm::scale(glm::mat4(1.0f), glm::vec3(half, 1.0f, half)));
			glDrawArrays(GL_TRIANGLES, 0, 6);
		}
		pendingReveals.clear();

		glBlendEquation(GL_FUNC_ADD);  //--- 다른 곳에서 쓰는 기본값으로 복구
		glDisable(GL_BLEND);
		glEnable(GL_DEPTH_TEST);

		glBindFramebuffer(GL_FRAMEBUFFER, 0);
		glViewport(prevViewport[0], prevViewport[1], prevViewport[2], prevViewport[3]);
	}

	//--- 지금 뷰포트(미니맵 자리)에 방문 마스크를 곱해서 덮어씌움: 안 가본 곳은 검게
	void draw_minimap_fog() {
		fogShader->use();
		fogShader->setInt("maskTex", 0);
		glActiveTexture(GL_TEXTURE0);
		glBindTexture(GL_TEXTURE_2D, maskTex);

		glDisable(GL_DEPTH_TEST);
		glEnable(GL_BLEND);
		glBlendFunc(GL_DST_COLOR, GL_ZERO);  //--- 곱하기 블렌딩: 이미 그려진 색 * 마스크 값

		glBindVertexArray(fogQuadVao);
		glDrawArrays(GL_TRIANGLES, 0, 6);

		glDisable(GL_BLEND);
		glEnable(GL_DEPTH_TEST);

		floorShader->use();  //--- 다음(플레이어/몬스터 마커)이 floorShader를 쓰므로 되돌려놓음
	}

	// 체력바
	GLuint barVao = 0, barVbo = 0;

	void init_health_bar()
	{
		//--- 가운데가 원점인 1x1 사각형 (법선은 안 씀)
		float d[] = {
			-0.5f, -0.5f, 0.0f,  0,0,1,
			 0.5f, -0.5f, 0.0f,  0,0,1,
			 0.5f,  0.5f, 0.0f,  0,0,1,
			-0.5f, -0.5f, 0.0f,  0,0,1,
			 0.5f,  0.5f, 0.0f,  0,0,1,
			-0.5f,  0.5f, 0.0f,  0,0,1,
		};
		glGenVertexArrays(1, &barVao);
		glBindVertexArray(barVao);
		glGenBuffers(1, &barVbo);
		glBindBuffer(GL_ARRAY_BUFFER, barVbo);
		glBufferData(GL_ARRAY_BUFFER, sizeof(d), d, GL_STATIC_DRAW);
		glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)0);
		glEnableVertexAttribArray(0);
		glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)(3 * sizeof(float)));
		glEnableVertexAttribArray(1);
	}

	const float HEALTH_BAR_WIDTH = 1.0f;
	const float HEALTH_BAR_HEIGHT = 0.12f;
	const float HEALTH_BAR_Y_OFFSET = 2.3f;  //--- 몬스터 머리 위로 띄우는 높이
	const float HEALTH_BAR_MAX_DIST = 30.0f; //--- 이보다 멀리 있는 몬스터는 체력바를 안 그림 (근처 몬스터만)

	//--- center에 right/up으로 카메라를 보도록 세운 사각형 하나 그리기
	void drawBar(Shader* shader, const glm::vec3& center, const glm::vec3& right, const glm::vec3& up, float w, float h, const glm::vec3& color)
	{
		glm::mat4 model(1.0f);
		model[0] = glm::vec4(right * w, 0.0f);
		model[1] = glm::vec4(up * h, 0.0f);
		model[2] = glm::vec4(glm::cross(right, up), 0.0f);
		model[3] = glm::vec4(center, 1.0f);

		shader->setMat4("model", model);
		shader->setVec3("objectColor", color);
		glBindVertexArray(barVao);
		glDrawArrays(GL_TRIANGLES, 0, 6);
	}

	void draw_health_bars(const glm::mat4& view, const glm::mat4& projection)
	{
		floorShader->use();
		floorShader->setMat4("view", view);
		floorShader->setMat4("projection", projection);
		floorShader->setBool("unlit", true);
		floorShader->setBool("useTexture", false);
		//--- 벽이나 몬스터 자기 몸에 가려지면 정작 봐야 할 체력바가 안 보이니, 항상 위에 보이게 함
		//--- 대신 너무 먼 몬스터(벽 너머 등)까지 뚫고 보이지 않도록 가까운 몬스터만 그림
		glDisable(GL_DEPTH_TEST);

		glm::vec3 right = camera->right();
		glm::vec3 up(0.0f, 1.0f, 0.0f);

		for (const Monster& m : monsters) {
			if (m.hp <= 0)
				continue;
			if (glm::length(m.pos - camera->position) > HEALTH_BAR_MAX_DIST)
				continue;

			glm::vec3 barPos = m.pos + glm::vec3(0.0f, HEALTH_BAR_Y_OFFSET, 0.0f);

			//--- 바탕 (어두운 테두리 칸)
			drawBar(floorShader, barPos, right, up, HEALTH_BAR_WIDTH, HEALTH_BAR_HEIGHT, glm::vec3(0.1f, 0.1f, 0.1f));

			//--- 남은 체력만큼 왼쪽부터 채우는 빨간 칸
			float ratio = (float)m.hp / (float)MONSTER_MAX_HP;
			if (ratio > 0.0f) {
				float pad = 0.05f;
				float usableWidth = HEALTH_BAR_WIDTH - pad * 2.0f;
				float innerWidth = usableWidth * ratio;
				glm::vec3 outerLeft = barPos - right * (HEALTH_BAR_WIDTH * 0.5f);
				glm::vec3 innerCenter = outerLeft + right * (pad + innerWidth * 0.5f);
				drawBar(floorShader, innerCenter, right, up, innerWidth, HEALTH_BAR_HEIGHT - pad, glm::vec3(0.85f, 0.1f, 0.1f));
			}
		}

		glEnable(GL_DEPTH_TEST);
		floorShader->setBool("unlit", false);
	}



	const float PLAYER_COLLIDE_RADIUS = 0.5f;
	bool player_is_blocked(const glm::vec3& pos) {
		if (maze_is_blocked(pos))
			return true;

		float minDist = PLAYER_COLLIDE_RADIUS + MONSTER_COLLIDE_RADIUS;
		for (const Monster& m : monsters) {
			if (m.hp <= 0)
				continue;
			float dx = pos.x - m.pos.x;
			float dz = pos.z - m.pos.z;
			if ((dx * dx + dz * dz) < (minDist * minDist))
				return true;
		}
		return false;
	}

	void draw_scope_world(const glm::mat4& view, const glm::mat4& projection) {
		floorShader->use();
		floorShader->setMat4("view", view);
		floorShader->setMat4("projection", projection);
		floorShader->setVec3("lightPos", lightPos);

		//Fog
		floorShader->setVec3("fogColor", glm::vec3(0.25f, 0.25f, 0.25f));
		floorShader->setVec2("fogMin", glm::vec2(-110.0f, -110.0f));
		floorShader->setVec2("fogMax", glm::vec2(-10.0f, -10.0f));

		floorShader->setVec2("fogMin2", glm::vec2(20.0f, 20.0f));
		floorShader->setVec2("fogMax2", glm::vec2(110.0f, 110.0f));
		floorShader->setFloat("fogMargin", 15.0f);
		floorShader->setFloat("fogDensity", fog_density);

		floorShader->setVec3("lightColor", lightColor);
		floorShader->setVec3("viewPos", camera->position);
		floorShader->setBool("lightOn", true);
		floorShader->setInt("unlit", 0);

		draw_maze(floorShader);
		draw_doors(floorShader);
		draw_portals(floorShader);
		draw_decals(floorShader);
		draw_item(floorShader);
		draw_textured_items(floorShader);
		draw_c4_world(floorShader);
		draw_bullets(floorShader);

		enemyTexShader->use();
		enemyTexShader->setMat4("viewTransform", view);
		enemyTexShader->setMat4("projectionTransform", projection);

		draw_monsters(enemyTexShader, true);  //--- 스코프 안에서는 텍스처 무시하고 고유색 단색으로

		//--- 깊이 테스트를 꺼놓고 그리므로, 몬스터보다 나중에 그려야 몸 위에 안 덮인다
		draw_health_bars(view, projection);
	}
}

//--- 조명 아이템 (inventory.cpp): 이 자리 기준 xz 30x30을 미니맵에서 밝힘 (다음 프레임 마스크 갱신 때 그림)
void minimap_reveal_area(const glm::vec3& center) {
	pendingReveals.push_back(center);
}

//--- 몬스터 종류별 키와 머리 위치 (enemy.cpp 모델 크기 x 0.13, 발밑 pos.y 기준)
struct MonsterShape { float height, headBottom, headTop, headHalf; };
MonsterShape monster_shape(MonsterType type) {
	switch (type) {
	case MONSTER_CRIPER:   return { 3.38f, 2.34f, 3.38f, 0.52f };
	case MONSTER_ENDERMAN: return { 6.50f, 5.46f, 6.50f, 0.52f };
	default:               return { 3.90f, 2.86f, 3.90f, 0.52f };  //--- 좀비 (스티브, 라코 포함)
	}
}

const int BODY_DAMAGE = 1;      //--- 몸에 맞으면
const int HEADSHOT_DAMAGE = 2;  //--- 머리에 맞으면 (몸의 2배)

// 총알이 몬스터에 맞았는지 검사. 맞았으면 true
//--- 보색이거나 무지개 물감 효과 중이면 피해, 머리면 HEADSHOT_DAMAGE
bool monster_hit(const glm::vec3& pos, float radius, int paintColorIndex) {
	for (Monster& m : monsters) {
		if (m.hp <= 0)
			continue;

		MonsterShape shape = monster_shape(m.type);
		float y = pos.y - m.pos.y;
		if (y < -radius || y > shape.height + radius)  //--- 머리 위로 지나간 총알은 안 맞음
			continue;
		
		float dx = pos.x - m.pos.x;
		float dz = pos.z - m.pos.z;
		
		float minDist = radius + MONSTER_COLLIDE_RADIUS;

		if (dx * dx + dz * dz < minDist * minDist) {
			bool canDamage = rainbow_active() || paintColorIndex == get_complementary_index(m.colorIndex);
			if (canDamage) {
				bool head = y >= shape.headBottom - radius
					&& fabsf(dx) < shape.headHalf + radius && fabsf(dz) < shape.headHalf + radius;
				m.hp -= head ? HEADSHOT_DAMAGE : BODY_DAMAGE;

				if (m.type == MONSTER_ENDERMAN && !m.hitSoundPlayed) {
					sound_play("Resources/enderman_sound.mp3", 0.8f);
					m.hitSoundPlayed = true;
				}
			}

			return true;
		}
	}
	return false;
}

//--- C4 폭발: 반경 안 몬스터는 색 상관없이 피해 (가까울수록 큼, 끝에서는 절반)
void monster_explosion(const glm::vec3& center, float radius, int damage) {
	for (Monster& m : monsters) {
		if (m.hp <= 0)
			continue;
		float dx = m.pos.x - center.x;
		float dz = m.pos.z - center.z;
		float dist = sqrtf(dx * dx + dz * dz);
		if (dist > radius)
			continue;
		float falloff = 1.0f - 0.5f * (dist / radius);
		m.hp -= (int)(damage * falloff);
	}
}

//--- C4가 날아가다 몬스터에 닿았는지 (닿은 몬스터 번호, 없으면 -1)
int monster_at(const glm::vec3& pos, float radius) {
	for (size_t i = 0; i < monsters.size(); i++) {
		const Monster& m = monsters[i];
		if (m.hp <= 0)
			continue;
		if (pos.y < m.pos.y - radius || pos.y > m.pos.y + monster_shape(m.type).height + radius)
			continue;
		float dx = pos.x - m.pos.x;
		float dz = pos.z - m.pos.z;
		float minDist = radius + MONSTER_COLLIDE_RADIUS;
		if (dx * dx + dz * dz < minDist * minDist)
			return (int)i;
	}
	return -1;
}

//--- 몬스터 위치 (C4가 붙어서 따라다닐 때). 죽었거나 없는 번호면 false
bool monster_position(int index, glm::vec3& outPos) {
	if (index < 0 || index >= (int)monsters.size() || monsters[index].hp <= 0)
		return false;
	outPos = monsters[index].pos;
	return true;
}

//--- 플레이어 체력 (HUD에서 하트로 표시할 때 씀)
int player_hp() { return playerHp; }
int player_max_hp() { return PLAYER_MAX_HP; }

void playmode::init()
{
	floorShader = new Shader("light_vertex.glsl", "light_fragment.glsl");
	enemyTexShader = new Shader("tex_vertex.glsl", "tex_fragment.glsl");
	fogShader = new Shader("fog_vertex.glsl", "fog_fragment.glsl");

	init_maze();
	init_item();
	init_gun();
	init_scope();

	init_palette();
	init_bullets();
	init_decals();
	init_health_bar();
	init_c4();
	init_inventory();
	init_doors();
	init_portals();
	init_ending();
	init_minimap_mask();
	init_explosion_particles();

	init_enemy();
	init_zombie_texture("Resources/zombie.png", zombieTex);
	init_zombie_texture("Resources/miku.png", mikuTex);
	init_zombie_texture("Resources/snowman.png", snowmanTex);
	init_zombie_texture("Resources/christmas_steve.png", steveTex);
	init_zombie_texture("Resources/rakko_skin.png", rakkoTex);
	init_enderman_texture("Resources/enderman_simple.png", endermanTex);
	init_criper_texture("Resources/criper.png", criperTex);
	init_monsters();

	introCamPos = glm::vec3(0.0f, 4.0f, 160.0f);  //--- "Color Maze" 사인(0,4,145)이 보이는 고정 지점. 여기서 그대로 게임 시작
	introCamYaw = -90.0f;                         //--- -z 방향(사인 쪽)을 보도록
	introState = INTRO_WAIT;

	camera = new Camera(introCamPos, introCamYaw);
	camera->isBlocked = player_is_blocked;
}

void playmode::finish()
{
	delete camera;
	camera = nullptr;
	delete floorShader;
	floorShader = nullptr;
}

void playmode::update(GLFWwindow* window, float dt)
{
	//--- 타이틀씬 대기 중엔 조작을 막음 (Start 누르면 KeyCallback에서 바로 시작 위치로 옮김)
	if (introState != INTRO_DONE)
		return;

	//--- 출구로 나가면 엔딩: 카메라는 엔딩이 움직이고, 조작/몬스터는 멈춤
	if (update_ending(dt, camera))
		return;

	//--- 죽으면 조작을 막고 하늘 보며 도는 연출 후 스폰 위치로 되돌림
	if (update_player_death(dt))
		return;

	camera->processKeyboard(window, dt);
	update_gun(window, camera, dt);
	update_palette(window, dt);
	update_bullets(window, camera, dt);
	update_item(dt);
	update_c4(dt);
	update_doors(dt);
	update_portals(dt, camera->position);  //--- 포탈 위에 서면 짝 포탈로 순간이동
	update_inventory(dt);
	update_monster_ai(dt);
	update_explosion_particles(dt);

	bigMapOpen = glfwGetKey(window, GLFW_KEY_TAB) == GLFW_PRESS;
}

void playmode::render()
{
	glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
	glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

	glViewport(0, 0, width, height);

	floorShader->use();

	glm::mat4 view = c4_camera_shake(camera->position) * camera->viewMatrix();  //--- C4 폭발 근처면 화면이 흔들림
	glm::mat4 proj;
	if (introState == INTRO_DONE) {
		proj = camera->projectionMatrix((float)width / (float)height);
		if (ending_active())
			proj = ending_projection((float)width / (float)height);  //--- 엔딩: 높이 올라가도 미로가 보이게 멀리까지
	}
	else {
		//--- 타이틀씬은 직각투영(원근감 없이)으로 봄
		float aspect = (float)width / (float)height;
		float halfH = 10.0f;
		float halfW = halfH * aspect;
		proj = glm::ortho(-halfW, halfW, -halfH, halfH, 0.01f, 200.0f);
	}
	floorShader->setMat4("view", view);
	floorShader->setMat4("projection", proj);

	floorShader->setVec3("lightPos", lightPos);

	// Fog
	floorShader->setVec3("fogColor", glm::vec3((0.25f, 0.25f, 0.25f)));
	floorShader->setVec2("fogMin", glm::vec2(-110.0f, -110.0f));
	floorShader->setVec2("fogMax", glm::vec2(-10.0f, -10.0f));

	floorShader->setVec2("fogMin2", glm::vec2(20.0f, 20.0f));
	floorShader->setVec2("fogMax2", glm::vec2(110.0f, 110.0f));
	floorShader->setFloat("fogMargin", 15.0f);
	floorShader->setFloat("fogDensity", fog_density * ending_fog_scale());  //--- 엔딩 때는 안개를 걷음

	floorShader->setVec3("lightColor", lightColor);
	floorShader->setVec3("viewPos", camera->position);
	floorShader->setBool("lightOn", introState == INTRO_DONE);
	floorShader->setInt("unlit", introState == INTRO_DONE ? 0 : 1);  //--- 타이틀씬은 조명 없이 평평한 색으로

	draw_maze(floorShader);
	draw_doors(floorShader);
	draw_portals(floorShader);
	draw_decals(floorShader);
	floorShader->setInt("unlit", introState == INTRO_DONE ? 0 : 1);  //--- draw_decals가 내부에서 unlit을 0으로 되돌려놔서 다시 맞춤

	draw_item(floorShader);
	draw_title_sign(floorShader);
	draw_press_prompt(floorShader);
	draw_textured_items(floorShader);
	draw_c4_world(floorShader);

	enemyTexShader->use();
	enemyTexShader->setMat4("viewTransform", view);
	enemyTexShader->setMat4("projectionTransform", proj);

	draw_monsters(enemyTexShader);

	//--- 깊이 테스트를 꺼놓고 그리므로, 몬스터보다 나중에 그려야 몸 위에 안 덮인다
	draw_health_bars(view, proj);

	floorShader->use();
	draw_explosion_particles(floorShader);  //--- 크리퍼가 터질 때 하얀 원 billboard 연출
	draw_bullets(floorShader);

	//--- 타이틀씬 중엔 총/크로스헤어/팔레트/인벤토리/미니맵 다 숨김 (사인 보여주는 중). 엔딩 중에도 숨김
	if (introState == INTRO_DONE && !ending_active()) {
		draw_gun(floorShader, camera);
		draw_crosshair(floorShader, width, height);
		draw_palette(floorShader, width, height);
		draw_inventory(floorShader, width, height);

		float aimAmount = gun_aim_amount();
		if (aimAmount > 0.01f)
			draw_scopelens(draw_scope_world, camera, width, height, aimAmount);

		update_minimap_mask();  //--- 플레이어 주변을 방문한 곳으로 표시 (미니맵 안개용)
	}

	if (introState == INTRO_DONE && !ending_active()) {
		floorShader->use();
		glm::mat4 top_view = glm::lookAt(glm::vec3(0.0f, 150.0f, 0.0f), glm::vec3(0.0f, 0.0f, 0.0f), glm::vec3(0.0f, 0.0f, -1.0f));
		glm::mat4 top_proj = glm::ortho(-110.0f, 110.0f, -110.0f, 110.0f, 0.1f, 300.0f);

		int minimap = 550;

		glViewport(width - minimap - 20, height - minimap * 3.2, minimap, minimap);
		glClear(GL_DEPTH_BUFFER_BIT);

		floorShader->setMat4("view", top_view);
		floorShader->setMat4("projection", top_proj);
		floorShader->setInt("unlit", 1);

		draw_maze(floorShader);
		draw_doors(floorShader);
		draw_portals(floorShader);
		draw_item(floorShader);
		draw_monster_heads(floorShader);  //--- 안 가본 곳은 밑에서 fog가 덮으므로, fog보다 먼저 그려야 안 가본 곳의 좀비가 안 보임
		draw_minimap_fog();  //--- 안 가본 곳은 검게 덮어씌움 (플레이어 마커는 이 위에 그려서 항상 보이게)
		draw_player_head(floorShader, camera->position);

		//--- Tab을 누르고 있으면: 화면 중앙에 훨씬 큰 미니맵을 한 번 더 그려서 덮어씌움
		if (bigMapOpen) {
			int bigSize = (int)(height * 0.85f);
			int bigX = (width - bigSize) / 2;
			int bigY = (height - bigSize) / 2;

			glViewport(bigX, bigY, bigSize, bigSize);
			glClear(GL_DEPTH_BUFFER_BIT);

			floorShader->setMat4("view", top_view);
			floorShader->setMat4("projection", top_proj);
			floorShader->setInt("unlit", 1);

			draw_maze(floorShader);
			draw_doors(floorShader);
			draw_portals(floorShader);
			draw_item(floorShader);
			draw_monster_heads(floorShader);
			draw_minimap_fog();
			draw_player_head(floorShader, camera->position);
		}
	}

	draw_ending(floorShader, width, height);  //--- 엔딩: 미로를 다 내려다보면 CLEAR와 클리어 시간
}

void playmode::KeyCallback(GLFWwindow* window, int key, int action)
{
	if (action != GLFW_PRESS)
		return;

	//--- 타이틀씬에서 아무 키나 누르면(Start) 카메라는 그대로 두고 원근투영으로만 전환
	if (introState == INTRO_WAIT) {
		introState = INTRO_DONE;
		return;
	}

	if (ending_active() || dying)
		return;  //--- 엔딩/죽는 연출 중엔 조작 막음

	if (key == GLFW_KEY_M) {
		camera->toggleAdminMode();
		inventory_set_admin(camera->adminMode);  //--- 관리자 모드면 모든 아이템 (테스트용)
	}

	//--- E: 문 앞이면 문 (열쇠로 열기), 아니면 상자
	if (key == GLFW_KEY_E && !door_interact(camera->position))
		item_interact(camera->position);

	//--- 아이템 창: 1~5로 칸 고르기, G로 고른 아이템 사용
	if (key >= GLFW_KEY_1 && key <= GLFW_KEY_5)
		inventory_select(key - GLFW_KEY_1);

	if (key == GLFW_KEY_G)
		inventory_use(camera->position, camera->front());
}

void playmode::onMouseMove(GLFWwindow* window, double xpos, double ypos)
{
	if (introState != INTRO_DONE || ending_active() || dying)
		return;  //--- 타이틀씬/엔딩/죽는 연출 중엔 마우스로 시점이 안 돌아가게

	//--- F를 눌러 팔레트가 열려 있으면: 마우스는 시점 회전이 아니라 색 고르는 방향으로 씀
	if (is_palette_open())
		palette_on_mouse_move(xpos, ypos);
	else
		camera->processMouse(xpos, ypos);
}

void playmode::onMouseScroll(GLFWwindow* window, double x, double y)
{
	palette_on_scroll(y);
}