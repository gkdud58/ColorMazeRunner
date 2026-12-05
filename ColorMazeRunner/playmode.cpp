#include <vector>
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
#include "playmode.h"


void init_maze();
void draw_maze(Shader* shader);
bool maze_is_blocked(const glm::vec3& pos);

void init_item();
void draw_item(Shader* shader);
void draw_player_head(Shader* shader, const glm::vec3& playerPos);
void draw_textured_items(Shader* shader);

void init_enemy();

void init_zombie_texture(const char* textureFile, GLuint& outTexture);
void init_criper_texture(const char* textureFile, GLuint& outTexture);
void init_enderman_texture(const char* textureFile, GLuint& outTexture);

void bind_texture(Shader* shader, GLuint texture);

void draw_zombie_textured(Shader* shader, glm::vec3 worldPos);
void draw_criper_textured(Shader* shader, glm::vec3 worldPos);
void draw_enderman_textured(Shader* shader, glm::vec3 worldPos);

extern GLint width, height;  //--- main.cpp에서 만듦 (윈도우 프레임버퍼 크기)

namespace {
	Shader* floorShader = nullptr;
	Shader* enemyTexShader = nullptr;
	Camera* camera = nullptr;

	// 플레이어 카메라 y축
	const float PLAYER_EYE_HEIGHT = 3.5f;

	const glm::vec3 lightPos = glm::vec3(0.0f, 15.0f, 10.0f);
	const glm::vec3 lightColor = glm::vec3(1.0f, 1.0f, 1.0f);

	GLuint zombieTex, steveTex, rakkoTex, endermanTex, criperTex;

	enum MonsterType { MONSTER_ZOMBIE, MONSTER_CRIPER, MONSTER_ENDERMAN };

	const int MONSTER_MAX_HP = 3;      //--- 보색으로 몇 번 맞아야 죽는지

	struct Monster {
		MonsterType type;
		GLuint texture;
		glm::vec3 pos;
		int colorIndex;   //--- 이 몬스터 고유 물감 색 (팔레트 인덱스 0~7)
		int hp;
	};

	std::vector<Monster> monsters;

	void init_monsters() {
		monsters.clear();
		monsters.push_back({ MONSTER_ZOMBIE,zombieTex, glm::vec3(5.0f, 0.0f, 108.0f),0, MONSTER_MAX_HP });
		monsters.push_back({ MONSTER_ZOMBIE,steveTex, glm::vec3(-5.0f, 0.0f, 108.0f),2, MONSTER_MAX_HP });
		monsters.push_back({ MONSTER_ZOMBIE,rakkoTex, glm::vec3(10.0f, 0.0f, 108.0f),4, MONSTER_MAX_HP });
		monsters.push_back({ MONSTER_ENDERMAN, endermanTex, glm::vec3(-15.0f, 0.0f, 108.0f), 6, MONSTER_MAX_HP });
		monsters.push_back({ MONSTER_CRIPER,criperTex,glm::vec3(-20.0f, 0.0f, 108.0f), 1, MONSTER_MAX_HP });
	}

	void draw_monsters(Shader* shader) {
		for (const Monster& m : monsters) {
			if (m.hp <= 0)
				continue;

			bind_texture(shader, m.texture);
			shader->setVec3("tintColor", get_palette_color(m.colorIndex));
			switch (m.type) {
			case MONSTER_ZOMBIE:   
				draw_zombie_textured(shader, m.pos);   
				break;
			case MONSTER_CRIPER:   
				draw_criper_textured(shader, m.pos);   
				break;
			case MONSTER_ENDERMAN: 
				draw_enderman_textured(shader, m.pos); 
				break;
			}
		}
	}



	const float PLAYER_COLLIDE_RADIUS = 0.5f;
	const float MONSTER_COLLIDE_RADIUS = 0.6f;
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
}

// 총알이 몬스터에 맞았는지 검사. 맞았으면 true
bool monster_hit(const glm::vec3& pos, float radius, int paintColorIndex) {
	for (Monster& m : monsters) {
		if (m.hp <= 0)
			continue;
		
		float dx = pos.x - m.pos.x;
		float dz = pos.z - m.pos.z;
		
		float minDist = radius + MONSTER_COLLIDE_RADIUS;

		if (dx * dx + dz * dz < minDist * minDist) {
			if (paintColorIndex == get_complementary_index(m.colorIndex))
				m.hp--;
			
			return true;
		}
	}
	return false;
}

void playmode::init()
{
	floorShader = new Shader("light_vertex.glsl", "light_fragment.glsl");
	enemyTexShader = new Shader("tex_vertex.glsl", "tex_fragment.glsl");

	init_maze();
	init_item();
	init_gun();
	init_palette();
	init_bullets();
	init_decals();

	init_enemy();
	init_zombie_texture("Resources/zombie.png", zombieTex);
	init_zombie_texture("Resources/christmas_steve.png", steveTex);
	init_zombie_texture("Resources/rakko_skin.png", rakkoTex);
	init_enderman_texture("Resources/enderman_simple.png", endermanTex);
	init_criper_texture("Resources/criper.png", criperTex);
	init_monsters();

	camera = new Camera(glm::vec3(0.0f, PLAYER_EYE_HEIGHT, 115.0f), -90.0f);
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
	camera->processKeyboard(window, dt);
	update_gun(window, camera, dt);
	update_palette(window, dt);
	update_bullets(window, camera, dt);
}

void playmode::render()
{
	glClearColor(0.5f, 0.7f, 1.0f, 1.0f);
	glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

	glViewport(0, 0, width, height);

	floorShader->use();

	glm::mat4 view = camera->viewMatrix();
	glm::mat4 proj = camera->projectionMatrix((float)width / (float)height);
	floorShader->setMat4("view", view);
	floorShader->setMat4("projection", proj);

	floorShader->setVec3("lightPos", lightPos);
	floorShader->setVec3("lightColor", lightColor);
	floorShader->setVec3("viewPos", camera->position);
	floorShader->setBool("lightOn", true);
	floorShader->setInt("unlit", 0);

	draw_maze(floorShader);
	draw_decals(floorShader);

	draw_item(floorShader);
	draw_textured_items(floorShader);

	enemyTexShader->use();
	enemyTexShader->setMat4("viewTransform", view);
	enemyTexShader->setMat4("projectionTransform", proj);

	draw_monsters(enemyTexShader);

	floorShader->use();
	draw_bullets(floorShader);
	draw_gun(floorShader, camera);
	draw_crosshair(floorShader, width, height);
	draw_palette(floorShader, width, height);

	glm::mat4 top_view = glm::lookAt(glm::vec3(0.0f, 150.0f, 0.0f), glm::vec3(0.0f, 0.0f, 0.0f), glm::vec3(0.0f, 0.0f, -1.0f));
	glm::mat4 top_proj = glm::ortho(-110.0f, 110.0f, -110.0f, 110.0f, 0.1f, 300.0f);

	int minimap = 550;

	glViewport(width - minimap - 20, height - minimap * 3.2, minimap, minimap);
	glClear(GL_DEPTH_BUFFER_BIT);

	floorShader->setMat4("view", top_view);
	floorShader->setMat4("projection", top_proj);
	floorShader->setInt("unlit", 1);

	draw_maze(floorShader);
	draw_item(floorShader);
	draw_player_head(floorShader, camera->position);
}

void playmode::KeyCallback(GLFWwindow* window, int key, int action)
{
	if (action != GLFW_PRESS)
		return;

	if (key == GLFW_KEY_M)
		camera->toggleAdminMode();
}

void playmode::onMouseMove(GLFWwindow* window, double xpos, double ypos)
{
	camera->processMouse(xpos, ypos);
}

void playmode::onMouseScroll(GLFWwindow* window, double x, double y)
{
	palette_on_scroll(y);
}