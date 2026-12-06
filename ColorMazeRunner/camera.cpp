#include "Camera.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include "sound.h"
#include <GL/glew.h>
#include <GL/glfw3.h>
#include <gl/glm/gtc/matrix_transform.hpp>

namespace {
	const glm::vec3 WORLD_UP = glm::vec3(0.0f, 1.0f, 0.0f);
	const float PITCH_LIMIT = 89.0f;  //--- 90도가 되면 깨지므로 89로 제한
}

Camera::Camera(const glm::vec3& startPos, float startYaw)
	: position(startPos), yaw(startYaw), pitch(0.0f), fov(75.0f),
	moveSpeed(6.5f), sprintMultiplier(1.8f), isSprinting(false),  //--- 걷기 6.5, 달리기 6.5*1.8 = 11.7
	mouseSensitivity(0.1f), 
	// 헤드밥
	bobPhase(0.0f), bobBlend(0.0f), bobVerticalAmount(0.15f), bobHorizontalAmount(0.08f),
	// 점프: 최고 높이 = jumpSpeed^2 / (2*gravity) = 10*10/(2*20) = 2.5, 공중에 약 1초 (눈 높이 5 기준)
	groundHeight(startPos.y), verticalVelocity(0.0f), onGround(true), jumpSpeed(10.0f), gravity(20.0f),
	// 관리자 모드
	adminMode(false), adminSpeed(30.0f),

	isBlocked(nullptr)
{}

//--- 구면 좌표 -> 방향 벡터
//--- yaw는 xz 평면에서의 각도, pitch는 위아래 각도
glm::vec3 Camera::front() const
{
	float y = glm::radians(yaw);
	float p = glm::radians(pitch);
	glm::vec3 dir;
	dir.x = cos(y) * cos(p);
	dir.y = sin(p);
	dir.z = sin(y) * cos(p);
	return glm::normalize(dir);
}

glm::vec3 Camera::flatFront() const
{
	float y = glm::radians(yaw);
	return glm::normalize(glm::vec3(cos(y), 0.0f, sin(y)));
}

glm::vec3 Camera::right() const
{
	return glm::normalize(glm::cross(flatFront(), WORLD_UP));
}

glm::mat4 Camera::viewMatrix() const
{
	// 헤드밥
	glm::vec3 eye = position;
	eye.y += sin(bobPhase*2) * bobVerticalAmount * bobBlend;
	eye += right() * sin(bobPhase) * bobHorizontalAmount * bobBlend;

	return glm::lookAt(eye, eye + front(), WORLD_UP);
}

glm::mat4 Camera::projectionMatrix(float aspect) const
{
	//--- near를 0.1에서 0.01로 줄임: 스코프 조준 중엔 눈이 렌즈에서 0.1보다 가까이 있어서 0.1이면 렌즈가 잘려 안 보임
	return glm::perspective(glm::radians(fov), aspect, 0.01f, 200.0f);
}

void Camera::processMouse(float dx, float dy)
{
	yaw += dx * mouseSensitivity;
	pitch -= dy * mouseSensitivity;  //--- 화면 y는 아래로 갈수록 커지므로 빼준다

	if (pitch > PITCH_LIMIT) pitch = PITCH_LIMIT;
	if (pitch < -PITCH_LIMIT) pitch = -PITCH_LIMIT;

	//--- yaw가 계속 커지지 않게 0~360 사이로 유지
	yaw = fmod(yaw, 360.0f);
}

void Camera::processJump(GLFWwindow* window, float dt)
{
	//--- 땅에 있을 때 Space를 누르면 위로 튀어 오른다
	if (onGround && glfwGetKey(window, GLFW_KEY_SPACE) == GLFW_PRESS) {
		verticalVelocity = jumpSpeed;
		onGround = false;
	}

	if (onGround)
		return;

	//--- 공중: 중력으로 속도가 줄다가 아래로 떨어진다
	verticalVelocity -= gravity * dt;
	position.y += verticalVelocity * dt;

	//--- 바닥에 닿으면 착지
	if (position.y <= groundHeight) {
		position.y = groundHeight;
		verticalVelocity = 0.0f;
		onGround = true;
		sound_play("Resources/jump.mp3", 0.3f);  //--- 착지 소리
	}
}

void Camera::toggleAdminMode()
{
	adminMode = !adminMode;
	//--- 콘솔 창에 표시 (한글은 콘솔 인코딩 때문에 깨질 수 있어 영어로)
	printf(adminMode ? "[ADMIN MODE ON] Space: up, Ctrl: down, Shift: faster, no wall collision\n" : "[ADMIN MODE OFF]\n");

	if (!adminMode) {
		//--- 끄면 중력으로 다시 바닥에 내려온다 (공중이면 떨어지고, 바닥 아래면 바로 바닥으로)
		verticalVelocity = 0.0f;
		onGround = false;
	}
}

void Camera::processFly(GLFWwindow* window, float dt)
{
	//--- 바라보는 방향 그대로 이동 (위를 보고 W를 누르면 위로 날아감)
	glm::vec3 dir(0.0f);
	if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS) dir += front();
	if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS) dir -= front();
	if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS) dir += right();
	if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS) dir -= right();
	if (glfwGetKey(window, GLFW_KEY_SPACE) == GLFW_PRESS) dir += WORLD_UP;
	if (glfwGetKey(window, GLFW_KEY_LEFT_CONTROL) == GLFW_PRESS) dir -= WORLD_UP;

	//--- 날 때는 헤드밥 없이
	bobBlend = (bobBlend > 0.1f) ? bobBlend - 0.1f : 0.0f;
	isSprinting = false;

	if (glm::length(dir) < 0.0001f)
		return;

	bool shift = glfwGetKey(window, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS
		|| glfwGetKey(window, GLFW_KEY_RIGHT_SHIFT) == GLFW_PRESS;
	float speed = adminSpeed * (shift ? 2.0f : 1.0f);

	position += glm::normalize(dir) * speed * dt;  //--- 충돌 검사 없음 (벽 통과)
}

void Camera::processKeyboard(GLFWwindow* window, float dt)
{
	if (adminMode) {
		processFly(window, dt);
		return;
	}

	processJump(window, dt);  //--- 점프는 걷지 않을 때도 계산해야 하므로 맨 앞에서

	glm::vec3 dir(0.0f);
	if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS) dir += flatFront();
	if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS) dir -= flatFront();
	if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS) dir += right();
	if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS) dir -= right();


	// 헤드밥
	bool moving = glm::length(dir) > 0.0001f;
	if (!moving) {
		isSprinting = false;

		if (bobBlend > 0.1f) {
			bobBlend -= 0.1f;
		}
		else {
			bobBlend = 0.0f;
		}

		return;
	}



	//--- Shift(왼쪽/오른쪽 둘 다)를 누르고 움직이면 달리기
	bool shift = glfwGetKey(window, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS
		|| glfwGetKey(window, GLFW_KEY_RIGHT_SHIFT) == GLFW_PRESS;
	isSprinting = shift;

	float speed;
	if (isSprinting) {
		speed = moveSpeed * sprintMultiplier;
	}
	else {
		speed = moveSpeed;
	}

	glm::vec3 delta = glm::normalize(dir) * speed * dt;

	//--- 이미 벽 안에 끼어 있으면(관리자 모드를 벽 속에서 끈 경우) 빠져나갈 수 있게 충돌 검사를 건너뜀
	bool stuck = (isBlocked != nullptr && isBlocked(position));

	glm::vec3 next = position;
	next.x += delta.x;
	if (isBlocked == nullptr || stuck || !isBlocked(next))
		position.x = next.x;

	next = position;
	next.z += delta.z;
	if (isBlocked == nullptr || stuck || !isBlocked(next))
		position.z = next.z;




	// 헤드밥 (공중에서는 발걸음 흔들림 없이 서서히 멈춤)
	if (!onGround) {
		bobBlend = (bobBlend > 0.1f) ? bobBlend - 0.1f : 0.0f;
		return;
	}

	//--- 발소리: 헤드밥이 아래로 내려가는 순간(sin(bobPhase*2)의 최저점)마다 한 발
	float stepBefore = floorf((bobPhase + 0.785398f) / 3.14159265f);
	bobPhase += dt * speed * 0.6;
	float stepAfter = floorf((bobPhase + 0.785398f) / 3.14159265f);
	if (stepAfter != stepBefore) {
		static const char* STEPS[] = { "Resources/step1.wav", "Resources/step2.wav", "Resources/step3.wav", "Resources/step4.wav" };
		sound_play(STEPS[rand() % 4], isSprinting ? 0.55f : 0.35f);  //--- 달릴 때 더 크게
	}

	if (bobBlend < 1.0f) {
		bobBlend += 0.1f;
	}
	else {
		bobBlend = 1.0f;
	}
}