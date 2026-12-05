#include "palette.h"
#include "Shader.h"

#include <cmath>
#include <vector>
#include <GL/glew.h>
#include <GL/glfw3.h>
#include <gl/glm/gtc/matrix_transform.hpp>

//--- 화면 픽셀 좌표(왼쪽 아래 0,0)에 2D로 그린다. 바퀴는 반지름 1짜리로 만들어 두고 scale로 크기를 맞춘다.
//--- 색 칸 하나 = (색 조각 k, 명암 고리 i). 조각은 12시 방향에서 시작해 시계 방향으로 돈다.

namespace {
	const float PI = 3.14159265f;

	//====================== 색 / 모양 조절은 여기서 ======================

	//--- 색 조각 6개 (12시에서 시계 방향). 각 조각의 대표색 = 고를 때 나가는 물감 색
	const int COLOR_COUNT = 6;
	const glm::vec3 BASE_COLORS[COLOR_COUNT] = {
		glm::vec3(1.00f, 0.55f, 0.00f),  // 주황
		glm::vec3(1.00f, 0.85f, 0.10f),  // 노랑
		glm::vec3(0.35f, 0.80f, 0.10f),  // 초록
		glm::vec3(0.15f, 0.45f, 0.90f),  // 파랑
		glm::vec3(0.65f, 0.15f, 0.75f),  // 보라
		glm::vec3(0.90f, 0.10f, 0.05f),  // 빨강
	};

	const int RING_COUNT = 5;            //--- 명암 고리 개수 (안쪽 밝음 -> 바깥 어두움)
	const float INNER_RADIUS = 0.30f;    //--- 가운데 구멍 반지름 (바깥 반지름 1 기준)
	const float WHEEL_SIZE = 0.09f;      //--- 화면 높이 대비 바퀴 반지름 (0.09 = 지름이 화면 높이의 약 1/5.5)
	//--- 바퀴 가운데 위치 (화면 비율, 왼쪽 아래가 0,0). 평소 총이 오른쪽 아래에 있으므로 그 바로 왼쪽
	const float WHEEL_POS_X = 0.47f;
	const float WHEEL_POS_Y = 0.25f;
	const float SELECT_POP = 1.08f;      //--- 고른 조각을 바깥으로 얼마나 키워서 보여줄지
	const float OPEN_SPEED = 14.0f;      //--- 열리고 닫히는 속도

	const int ARC_STEPS = 10;            //--- 조각 하나의 호를 몇 번 쪼갤지 (많을수록 둥글게)
	const int DISC_STEPS = 48;

	const float STICK_SENSITIVITY = 0.0025f;  //--- 마우스 이동량 -> 가리키는 방향(스틱) 변화 속도
	const float STICK_DEADZONE = 0.15f;       //--- 가운데서 이 반지름 안쪽이면 방향을 아직 안 고른 것으로 봄

	//====================== 상태 ======================
	int selected = 5;            //--- 처음엔 빨강
	bool open = false;
	float openAmount = 0.0f;     //--- 0: 닫힘, 1: 완전히 열림 (부드럽게 커지는 애니메이션용)
	glm::vec2 stick(0.0f);       //--- F를 누른 동안 마우스가 가리키는 방향 (가운데 0 ~ 테두리 1)

	GLuint wheelVao = 0, wheelVbo = 0;
	GLuint discVao = 0, discVbo = 0;
	int cellFirst[COLOR_COUNT][RING_COUNT];  //--- 칸마다 VBO 안의 시작 위치
	int cellCount[COLOR_COUNT][RING_COUNT];  //--- 칸마다 꼭짓점 개수
	int discCount = 0;

	//--- 위치(3) + 법선(3): light 셰이더 형식에 맞춘다 (unlit로 그리므로 법선은 아무 값)
	void push(std::vector<float>& d, float x, float y)
	{
		d.push_back(x); d.push_back(y); d.push_back(0.0f);
		d.push_back(0.0f); d.push_back(0.0f); d.push_back(1.0f);
	}

	void upload(GLuint& vao, GLuint& vbo, const std::vector<float>& d)
	{
		glGenVertexArrays(1, &vao);
		glBindVertexArray(vao);
		glGenBuffers(1, &vbo);
		glBindBuffer(GL_ARRAY_BUFFER, vbo);
		glBufferData(GL_ARRAY_BUFFER, d.size() * sizeof(float), d.data(), GL_STATIC_DRAW);
		glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)0);
		glEnableVertexAttribArray(0);
		glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)(3 * sizeof(float)));
		glEnableVertexAttribArray(1);
	}

	//--- 조각 k의 시작/끝 각도 (라디안). 12시 = 90도에서 시계 방향으로 45도씩
	float sectorAngle(int k)
	{
		return glm::radians(90.0f - 360.0f / COLOR_COUNT * k);
	}

	float ringRadius(int i)
	{
		return INNER_RADIUS + (1.0f - INNER_RADIUS) * i / RING_COUNT;
	}

	//--- 고리 i(0=안쪽)의 색: 안쪽일수록 밝고 바깥일수록 어둡게
	glm::vec3 cellColor(int k, int i)
	{
		float shade = 1.05f - 0.10f * i;
		return glm::min(BASE_COLORS[k] * shade, glm::vec3(1.0f));
	}

	glm::mat4 TS(glm::vec2 t, float s)
	{
		return glm::scale(glm::translate(glm::mat4(1.0f), glm::vec3(t, 0.0f)), glm::vec3(s, s, 1.0f));
	}

	void drawDisc(Shader* shader, glm::vec2 center, float radius, const glm::vec3& color)
	{
		shader->setMat4("model", TS(center, radius));
		shader->setVec3("objectColor", color);
		glBindVertexArray(discVao);
		glDrawArrays(GL_TRIANGLES, 0, discCount);
	}

	void drawSector(Shader* shader, int k, const glm::mat4& model)
	{
		shader->setMat4("model", model);
		glBindVertexArray(wheelVao);
		for (int i = 0; i < RING_COUNT; i++) {
			shader->setVec3("objectColor", cellColor(k, i));
			glDrawArrays(GL_TRIANGLES, cellFirst[k][i], cellCount[k][i]);
		}
	}
}


void init_palette()
{
	//--- 바퀴: 칸마다 (호를 ARC_STEPS번 쪼갠) 사다리꼴들
	std::vector<float> d;
	for (int k = 0; k < COLOR_COUNT; k++) {
		float a0 = sectorAngle(k), a1 = sectorAngle(k + 1);
		for (int i = 0; i < RING_COUNT; i++) {
			float r0 = ringRadius(i), r1 = ringRadius(i + 1);
			cellFirst[k][i] = (int)(d.size() / 6);
			for (int s = 0; s < ARC_STEPS; s++) {
				float t0 = a0 + (a1 - a0) * s / ARC_STEPS;
				float t1 = a0 + (a1 - a0) * (s + 1) / ARC_STEPS;
				float c0 = cos(t0), s0 = sin(t0), c1 = cos(t1), s1 = sin(t1);
				push(d, c0 * r0, s0 * r0); push(d, c1 * r0, s1 * r0); push(d, c1 * r1, s1 * r1);
				push(d, c0 * r0, s0 * r0); push(d, c1 * r1, s1 * r1); push(d, c0 * r1, s0 * r1);
			}
			cellCount[k][i] = (int)(d.size() / 6) - cellFirst[k][i];
		}
	}
	upload(wheelVao, wheelVbo, d);

	//--- 원판 (가운데 구멍 색 표시, 테두리, 조준선 가운데 색 점)
	std::vector<float> c;
	for (int s = 0; s < DISC_STEPS; s++) {
		float t0 = 2.0f * PI * s / DISC_STEPS, t1 = 2.0f * PI * (s + 1) / DISC_STEPS;
		push(c, 0.0f, 0.0f); push(c, cos(t0), sin(t0)); push(c, cos(t1), sin(t1));
	}
	discCount = (int)(c.size() / 6);
	upload(discVao, discVbo, c);
}

void update_palette(GLFWwindow* window, float dt)
{
	bool wasOpen = open;
	open = glfwGetKey(window, GLFW_KEY_F) == GLFW_PRESS;

	if (open && !wasOpen)
		stick = glm::vec2(0.0f);  //--- 새로 열 때마다 가운데에서 다시 시작

	float target = open ? 1.0f : 0.0f;
	openAmount += (target - openAmount) * fmin(OPEN_SPEED * dt, 1.0f);
}

void palette_on_scroll(double yoffset)
{
	if (!open)  //--- F를 누르고 있을 때만 색이 바뀐다
		return;

	//--- 휠 앞으로: 시계 방향 다음 색 / 뒤로: 반시계 방향 이전 색
	if (yoffset > 0.0)
		selected = (selected + 1) % COLOR_COUNT;
	else if (yoffset < 0.0)
		selected = (selected + COLOR_COUNT - 1) % COLOR_COUNT;
}

void palette_on_mouse_move(double dx, double dy)
{
	if (!open)  //--- F를 누르고 있을 때만 방향으로 색을 고른다
		return;

	stick.x += (float)dx * STICK_SENSITIVITY;
	stick.y -= (float)dy * STICK_SENSITIVITY;  //--- 화면 y는 아래로 증가하므로 뒤집어줌

	float len = glm::length(stick);
	if (len > 1.0f)
		stick /= len;  //--- 바퀴 테두리 밖으로는 못 나가게

	if (len > STICK_DEADZONE) {
		//--- 가리키는 방향(각도)에서 가장 가까운 조각을 고른다 (12시 = 조각 0, 시계 방향)
		float deg = glm::degrees(atan2(stick.y, stick.x));
		float sectorWidth = 360.0f / COLOR_COUNT;
		int k = (int)lround((90.0f - deg) / sectorWidth - 0.5f);
		selected = ((k % COLOR_COUNT) + COLOR_COUNT) % COLOR_COUNT;
	}
}

void draw_palette(Shader* shader, int screenW, int screenH)
{
	shader->setMat4("view", glm::mat4(1.0f));
	shader->setMat4("projection", glm::ortho(0.0f, (float)screenW, 0.0f, (float)screenH, -1.0f, 1.0f));
	shader->setInt("unlit", 1);
	glDisable(GL_DEPTH_TEST);

	glm::vec2 center(screenW * 0.5f, screenH * 0.5f);

	if (openAmount < 0.02f) {
		//--- 닫혀 있을 때: 조준선 가운데에 지금 물감 색 점 (검은 테두리)
		drawDisc(shader, center, 4.5f, glm::vec3(0.0f));
		drawDisc(shader, center, 3.0f, BASE_COLORS[selected]);
	}
	else {
		float radius = screenH * WHEEL_SIZE * openAmount;
		center = glm::vec2(screenW * WHEEL_POS_X, screenH * WHEEL_POS_Y);  //--- 바퀴는 총 왼쪽에 (닫혔을 때 색 점은 화면 가운데 그대로)

		//--- 검은 테두리 (바퀴보다 조금 크게 깔기)
		drawDisc(shader, center, radius * SELECT_POP + 4.0f, glm::vec3(0.08f));

		//--- 고르지 않은 조각들
		for (int k = 0; k < COLOR_COUNT; k++)
			if (k != selected)
				drawSector(shader, k, TS(center, radius));

		//--- 고른 조각: 바깥으로 튀어나오게 키워서 맨 위에. 그 뒤에 조금 더 큰 흰 조각을 깔아 바깥 테두리처럼 보이게
		glm::mat4 pop = TS(center, radius * SELECT_POP);
		glBindVertexArray(wheelVao);
		shader->setMat4("model", TS(center, radius * SELECT_POP + 6.0f));
		shader->setVec3("objectColor", glm::vec3(1.0f));
		for (int i = 0; i < RING_COUNT; i++)
			glDrawArrays(GL_TRIANGLES, cellFirst[selected][i], cellCount[selected][i]);
		drawSector(shader, selected, pop);

		//--- 가운데 구멍: 흰 원 + 지금 고른 색
		drawDisc(shader, center, radius * INNER_RADIUS, glm::vec3(1.0f));
		drawDisc(shader, center, radius * INNER_RADIUS * 0.75f, BASE_COLORS[selected]);

		//--- 마우스가 가리키는 방향에 작은 점(조준점) 표시
		glm::vec2 stickPos = center + stick * radius;
		drawDisc(shader, stickPos, 7.0f, glm::vec3(0.08f));
		drawDisc(shader, stickPos, 4.0f, glm::vec3(1.0f));
	}

	glEnable(GL_DEPTH_TEST);
	shader->setInt("unlit", 0);
}

glm::vec3 get_paint_color() { return BASE_COLORS[selected]; }
int get_paint_index() { return selected; }
bool is_palette_open() { return open; }

glm::vec3 get_palette_color(int index) { 
	return BASE_COLORS[index % COLOR_COUNT]; 
}
int get_complementary_index(int index) {
	return (index + COLOR_COUNT / 2) % COLOR_COUNT;
}
int get_palette_color_count() { return COLOR_COUNT; }