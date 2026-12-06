#include <GL/glew.h>
#include <GL/glfw3.h>

#include "game_framework.h"
#include "playmode.h"
#include "sound.h"

GLint width, height;

void key_callback(GLFWwindow* window, int key, int scancode, int action, int mods) {
	// ESC: 프로그램 종료 (모드와 상관없이 공통)
	if (action == GLFW_PRESS && key == GLFW_KEY_ESCAPE)
		glfwSetWindowShouldClose(window, GLFW_TRUE);

	if (current_mode)
		current_mode->KeyCallback(window, key, action);
}

void scroll_callback(GLFWwindow* window, double xoffset, double yoffset) {
	if (current_mode)
		current_mode->onMouseScroll(window, xoffset, yoffset);
}

// 마우스: 이전 프레임 커서 위치 (이동량 계산용)
double lastMouseX = 0.0, lastMouseY = 0.0;
bool firstMouse = true;

void cursor_callback(GLFWwindow* window, double xpos, double ypos) {
	if (firstMouse) {
		lastMouseX = xpos;
		lastMouseY = ypos;
		firstMouse = false;
	}

	double dx = xpos - lastMouseX;
	double dy = ypos - lastMouseY;
	lastMouseX = xpos;
	lastMouseY = ypos;

	if (current_mode)
		current_mode->onMouseMove(window, dx, dy);
}

int main(int argc, char** argv)
{
	if (!glfwInit())
		return -1;

	glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
	glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
	glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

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

	glewExperimental = GL_TRUE;
	if (glewInit() != GLEW_OK)
	{
		glfwDestroyWindow(window);
		glfwTerminate();
		return -1;
	}

	glfwGetFramebufferSize(window, &width, &height);
	glViewport(0, 0, width, height);

	glEnable(GL_DEPTH_TEST);
	glDisable(GL_CULL_FACE);

	glfwSetKeyCallback(window, key_callback);
	glfwSetCursorPosCallback(window, cursor_callback);
	glfwSetScrollCallback(window, scroll_callback);

	//--- 커서를 숨기고 창 안에 가둔다 (FPS 방식)
	glfwSetInputMode(window, GLFW_CURSOR, GLFW_CURSOR_DISABLED);

	sound_init();                  //--- 사운드 엔진 켜기 (실패해도 게임은 소리 없이 돌아감)
	sound_play_bgm("Resources/bgm.mp3", 0.60f);  //--- 배경음악 (계속 반복)
	sound_set_random("Resources/laugh.mp3", 40.0f, 90.0f, 0.7f);  //--- 배경음악 중간중간 아이 웃음소리 (40~90초마다)

	change_mode(new playmode());  //--- 타이틀 화면(2D press 화면) 없이, playmode 안의 3D 타이틀씬부터 시작

	double lastTime = glfwGetTime();

	while (!glfwWindowShouldClose(window)) {
		double now = glfwGetTime();
		float dt = (float)(now - lastTime);
		lastTime = now;
		if (dt > 0.1f) dt = 0.1f;

		current_mode->update(window, dt);
		sound_update(dt);
		current_mode->render();

		glfwSwapBuffers(window);
		glfwPollEvents();
	}

	current_mode->finish();
	delete current_mode;
	sound_shutdown();
	glfwDestroyWindow(window);
	glfwTerminate();
	return 0;
}