#pragma once

#include "gamemode.h"

struct GLFWwindow;

struct playmode : public Gamemode {
	void init() override;
	void finish() override;
	void update(GLFWwindow* window, float dt) override;
	void render() override;

	void KeyCallback(GLFWwindow* window, int key, int action) override;
	
	void onMouseMove(GLFWwindow* window, double xpos, double ypos) override;
	void onMouseScroll(GLFWwindow* window, double x, double y) override;
	
	~playmode() {}
};