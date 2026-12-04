#pragma once

struct GLFWwindow;


struct Gamemode {
	virtual void init() = 0;
	virtual void finish() = 0;
	virtual void update(GLFWwindow* window, float dt) = 0;
	virtual void render() = 0;
	virtual void KeyCallback(GLFWwindow* window, int key, int action) {}

	virtual void onMouseMove(GLFWwindow* window, double xpos, double ypos) {}
	virtual void onMouseScroll(GLFWwindow* window, double x, double y) {}

	virtual ~Gamemode() {}
};