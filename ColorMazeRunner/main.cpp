#include <iostream>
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

//--- 사용자 정의 함수
void init_maze();
void draw_maze(Shader* shader);
bool maze_is_blocked(const glm::vec3& pos);  //--- 그 위치에 서면 벽과 겹치는지 (충돌 검사)

void init_item();
void draw_item(Shader* shader);
void draw_player_head(Shader* shader, const glm::vec3& playerPos);
void draw_textured_items(Shader* shader);

void init_enemy();

GLvoid drawScene();

// 몬스터
void init_zombie_texture(const char* textureFile, GLuint& outTexture);
void init_criper_texture(const char* textureFile, GLuint& outTexture);
void init_enderman_texture(const char* textureFile, GLuint& outTexture);

void bind_texture(Shader* shader, GLuint texture);

void draw_zombie_textured(Shader* shader, glm::vec3 worldPos);
void draw_criper_textured(Shader* shader, glm::vec3 worldPos);
void draw_enderman_textured(Shader* shader, glm::vec3 worldPos);

Shader* enemyTexShader = nullptr;

// ***************************************************************************************************************************************

//--- 필요한 변수 선언
GLint width, height;
Shader* floorShader = nullptr;

// 카메라 (1인칭 플레이어 시점)
const float PLAYER_EYE_HEIGHT = 3.0f;  // 바닥(y=0)에서 눈까지 높이
Camera* camera = nullptr;

// 마우스: 이전 프레임 커서 위치 (이동량 계산용)
double lastMouseX = 0.0, lastMouseY = 0.0;
bool firstMouse = true;  // 첫 입력 때 시점이 확 튀지 않게 하기 위한 플래그

// 조명
const glm::vec3 lightPos = glm::vec3(0.0f, 15.0f, 10.0f);
const glm::vec3 lightColor = glm::vec3(1.0f, 1.0f, 1.0f); // 조명 색



// 몬스터
GLuint zombieTex, steveTex, rakkoTex, endermanTex, criperTex;

//--- 몬스터 목록: 그리기와 충돌 검사가 같은 위치를 쓴다 (몬스터를 움직이려면 pos만 바꾸면 충돌도 따라감)
enum MonsterType { MONSTER_ZOMBIE, MONSTER_CRIPER, MONSTER_ENDERMAN };  // 좀비/스티브/랏코는 같은 모양(ZOMBIE)에 텍스처만 다름

struct Monster {
	MonsterType type;
	GLuint texture;
	glm::vec3 pos;
};

std::vector<Monster> monsters;

//--- 몬스터 추가/위치 수정은 여기서 (텍스처를 읽은 뒤에 호출해야 함)
void init_monsters() {
	monsters.clear();
	monsters.push_back({ MONSTER_ZOMBIE,   zombieTex,   glm::vec3(5.0f, 0.0f, 108.0f) });
	monsters.push_back({ MONSTER_ZOMBIE,   steveTex,    glm::vec3(-5.0f, 0.0f, 108.0f) });
	monsters.push_back({ MONSTER_ZOMBIE,   rakkoTex,    glm::vec3(10.0f, 0.0f, 108.0f) });
	monsters.push_back({ MONSTER_ENDERMAN, endermanTex, glm::vec3(-15.0f, 0.0f, 108.0f) });
	monsters.push_back({ MONSTER_CRIPER,   criperTex,   glm::vec3(-20.0f, 0.0f, 108.0f) });
}

void draw_monsters(Shader* shader) {
	for (const Monster& m : monsters) {
		bind_texture(shader, m.texture);
		switch (m.type) {
		case MONSTER_ZOMBIE:   draw_zombie_textured(shader, m.pos);   break;
		case MONSTER_CRIPER:   draw_criper_textured(shader, m.pos);   break;
		case MONSTER_ENDERMAN: draw_enderman_textured(shader, m.pos); break;
		}
	}
}

//--- 충돌 검사: 플레이어가 pos에 서면 벽이나 몬스터와 겹치는지
//--- 플레이어와 몬스터를 위에서 본 원으로 보고, 두 원의 중심 거리가 반지름 합보다 가까우면 겹침
const float PLAYER_COLLIDE_RADIUS = 0.5f;   // maze.cpp의 PLAYER_RADIUS와 같은 값
const float MONSTER_COLLIDE_RADIUS = 0.6f;  // 몬스터 몸통 반 폭 정도

bool player_is_blocked(const glm::vec3& pos) {
	if (maze_is_blocked(pos))
		return true;

	float minDist = PLAYER_COLLIDE_RADIUS + MONSTER_COLLIDE_RADIUS;
	for (const Monster& m : monsters) {
		float dx = pos.x - m.pos.x;
		float dz = pos.z - m.pos.z;
		if (dx * dx + dz * dz < minDist * minDist)
			return true;
	}
	return false;
}



//--- 그리기 콜백 함수
GLvoid drawScene() {
	glClearColor(0.5f, 0.7f, 1.0f, 1.0f);
	glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

	// 메인뷰포트
	glViewport(0, 0, width, height);

	floorShader->use();

	//--- 뷰잉 변환, 투영 변환 (카메라에서 받아옴)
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

	// ********************************************************************** 아이쳄
	draw_item(floorShader);
	draw_textured_items(floorShader);  //--- M4 + 스코프 비교용

	// ********************************************************************** 몬스터
	enemyTexShader->use();
	enemyTexShader->setMat4("viewTransform", view);
	enemyTexShader->setMat4("projectionTransform", proj);

	draw_monsters(enemyTexShader);  //--- 몬스터 위치는 init_monsters()에서

	//********************************************************************** 총
	floorShader->use();  //--- 다시 floorShader로 전환
	draw_bullets(floorShader);      //--- 물감 총알 (월드 안에 있으므로 총보다 먼저, 깊이 버퍼를 지우기 전에)
	draw_gun(floorShader, camera);  //--- 총은 항상 맨 마지막에 (벽/좀비보다 앞에 보이게, 깊이버퍼를 지우고 그림)
	draw_crosshair(floorShader, width, height);  //--- 화면 가운데 십자 조준선 (총보다도 위에)
	draw_palette(floorShader, width, height);    //--- F: 원형 물감 팔레트 (닫혀 있으면 조준선 가운데 색 점)




	// 미니맵뷰포트
	glm::mat4 top_view = glm::lookAt(glm::vec3(0.0f, 150.0f, 0.0f), glm::vec3(0.0f, 0.0f, 0.0f), glm::vec3(0.0f, 0.0f, -1.0f));  
	glm::mat4 top_proj = glm::ortho(-110.0f, 110.0f, -110.0f, 110.0f, 0.1f, 300.0f);


	int minimap = 550;

	glViewport(width - minimap - 20, height - minimap*3.2, minimap, minimap);
	glClear(GL_DEPTH_BUFFER_BIT);
	
	floorShader->setMat4("view", top_view);
	floorShader->setMat4("projection", top_proj);
	floorShader->setInt("unlit", 1);

	draw_maze(floorShader);
	draw_item(floorShader);
	draw_player_head(floorShader, camera->position);
}



void key_callback(GLFWwindow* window, int key, int scancode, int action, int mods) {
	if (action != GLFW_PRESS)
		return;

	// ESC: 프로그램 종료
	if (key == GLFW_KEY_ESCAPE)
		glfwSetWindowShouldClose(window, GLFW_TRUE);

	// M: 관리자 모드 켜기/끄기 (날아다니기, 빠른 이동, 벽 통과)
	if (key == GLFW_KEY_M)
		camera->toggleAdminMode();
}

//--- 마우스 휠: F를 누르고 있을 때 팔레트 색 바꾸기
void scroll_callback(GLFWwindow* window, double xoffset, double yoffset) {
	palette_on_scroll(yoffset);
}

void cursor_callback(GLFWwindow* window, double xpos, double ypos) {
	if (firstMouse) {
		lastMouseX = xpos;
		lastMouseY = ypos;
		firstMouse = false;
	}

	float dx = (float)(xpos - lastMouseX);
	float dy = (float)(ypos - lastMouseY);
	lastMouseX = xpos;
	lastMouseY = ypos;

	camera->processMouse(dx, dy);
}

// ***************************************************************************************************************************************
//--- 메인 함수
int main(int argc, char** argv)
{
	//--- GLFW 초기화
	if (!glfwInit())
		return -1;

	//--- OpenGL 버전 및 프로파일 설정
	glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
	glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
	glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

	//--- 윈도우 생성
	GLFWmonitor* monitor = glfwGetPrimaryMonitor();
	const GLFWvidmode* mode = glfwGetVideoMode(monitor);
	width = mode->width;
	height = mode->height;

	GLFWwindow* window = glfwCreateWindow(width, height, "Color Maze", monitor, nullptr);
	if (!window)
	{
		glfwTerminate();
		return -1;
	}

	glfwMakeContextCurrent(window);

	//--- GLEW 초기화
	glewExperimental = GL_TRUE;
	if (glewInit() != GLEW_OK)
	{
		glfwDestroyWindow(window);
		glfwTerminate();
		return -1;
	}

	//--- 실제 그려지는 픽셀 크기로 뷰포트 설정 (고DPI 모니터 대비)
	glfwGetFramebufferSize(window, &width, &height);
	glViewport(0, 0, width, height);

	glEnable(GL_DEPTH_TEST);
	glDisable(GL_CULL_FACE);

	//--- 세이더 읽어와서 세이더 프로그램 만들기
	floorShader = new Shader("light_vertex.glsl", "light_fragment.glsl");
	enemyTexShader = new Shader("tex_vertex.glsl", "tex_fragment.glsl");

	//--- VBO, VAO 생성하고 설정하기
	init_maze();
	init_item();
	init_gun();
	init_palette();
	init_bullets();

	// 몬스터
	init_enemy();
	init_zombie_texture("Resources/zombie.png", zombieTex);
	init_zombie_texture("Resources/christmas_steve.png", steveTex);
	init_zombie_texture("Resources/rakko_skin.png", rakkoTex);
	init_enderman_texture("Resources/enderman_simple.png", endermanTex);
	init_criper_texture("Resources/criper.png", criperTex);
	init_monsters();  //--- 텍스처를 다 읽은 뒤에 몬스터 목록 만들기
	

	//--- 카메라: 원점의 장애물에서 z+10 떨어진 곳에서 -z 방향(장애물 쪽)을 바라보며 시작
	camera = new Camera(glm::vec3(0.0f, PLAYER_EYE_HEIGHT, 115.0f), -90.0f);
	camera->isBlocked = player_is_blocked;  //--- 충돌 켜기 (벽, 몬스터를 뚫고 지나가지 못함)

	glfwSetKeyCallback(window, key_callback);
	glfwSetCursorPosCallback(window, cursor_callback);
	glfwSetScrollCallback(window, scroll_callback);

	//--- 커서를 숨기고 창 안에 가둔다 (FPS 방식: 마우스를 계속 움직여도 화면 끝에 막히지 않음)
	glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);

	double lastTime = glfwGetTime();

	//**************************렌더링 루프******************************
	while (!glfwWindowShouldClose(window)) {
		//--- 프레임 사이 시간(dt): 컴퓨터 속도와 상관없이 이동 속도를 일정하게 만든다
		double now = glfwGetTime();
		float dt = (float)(now - lastTime);
		lastTime = now;
		if (dt > 0.1f) dt = 0.1f;  // 창 이동 등으로 멈췄다 돌아왔을 때 순간이동 방지

		camera->processKeyboard(window, dt);
		update_gun(window, camera, dt);  //--- 좌클릭: 총열 회전 / 우클릭: 스코프 조준
		update_palette(window, dt);      //--- F 누르고 있으면 팔레트 열림
		update_bullets(window, camera, dt);  //--- 좌클릭 누르고 있으면 물감 공 연사

		drawScene();
		glfwSwapBuffers(window);
		glfwPollEvents();
	}


	//--- 종료
	delete camera;
	delete floorShader;
	glfwDestroyWindow(window);
	glfwTerminate();
	return 0;
}