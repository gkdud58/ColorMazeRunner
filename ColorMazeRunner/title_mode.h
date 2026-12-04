#pragma once

#include "gamemode.h"

struct GLFWwindow;

struct titlemode : public Gamemode {
	void init() override;
	void finish() override;
	void update(GLFWwindow* window, float dt) override;
	void render() override;
	void KeyCallback(GLFWwindow* window, int key, int action) override;
};