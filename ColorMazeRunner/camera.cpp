#include "Camera.h"

#include <cmath>
#include <GL/glew.h>
#include <GL/glfw3.h>
#include <gl/glm/gtc/matrix_transform.hpp>

namespace {
	const glm::vec3 WORLD_UP = glm::vec3(0.0f, 1.0f, 0.0f);
	const float PITCH_LIMIT = 89.0f;  //--- 90도가 되면 front와 up이 평행해져 lookAt이 깨지므로 89로 제한
}

Camera::Camera(const glm::vec3& startPos, float startYaw)
	: position(startPos), yaw(startYaw), pitch(0.0f), fov(75.0f),
	moveSpeed(5.0f), sprintMultiplier(1.8f), isSprinting(false),
	mouseSensitivity(0.1f), 
	// 헤드밥
	bobPhase(0.0f), bobBlend(0.0f), bobVerticalAmount(0.15f), bobHorizontalAmount(0.08f), 
	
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
	return glm::perspective(glm::radians(fov), aspect, 0.1f, 200.0f);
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

void Camera::processKeyboard(GLFWwindow* window, float dt)
{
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

	glm::vec3 next = position;
	next.x += delta.x;
	if (isBlocked == nullptr || !isBlocked(next))
		position.x = next.x;

	next = position;
	next.z += delta.z;
	if (isBlocked == nullptr || !isBlocked(next))
		position.z = next.z;




	// 헤드밥
	bobPhase += dt * speed * 0.6;

	if (bobBlend < 1.0f) {
		bobBlend += 0.1f;
	}
	else {
		bobBlend = 1.0f;
	}
}