#include "title_mode.h"
#include "playmode.h"
#include "game_framework.h"
#include "Shader.h"
#include "stb_image.h"

#include <GL/glew.h>
#include <GL/glfw3.h>
#include <gl/glm/glm.hpp>
#include <gl/glm/gtc/matrix_transform.hpp>

extern GLint width, height;

namespace {
	Shader* uiShader = nullptr;
	GLuint pressStartTex = 0;
	GLuint quadVAO = 0;
	int texW = 0, texH = 0;

	GLuint load_png(const char* filename, int& outW, int& outH)
	{
		int w, h, ch;
		stbi_set_flip_vertically_on_load(true);
		unsigned char* data = stbi_load(filename, &w, &h, &ch, 0);
		GLenum format = GL_RGB;
		if (ch == 4)
			format = GL_RGBA;

		GLuint tex;
		glGenTextures(1, &tex);
		glBindTexture(GL_TEXTURE_2D, tex);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		glTexImage2D(GL_TEXTURE_2D, 0, format, w, h, 0, format, GL_UNSIGNED_BYTE, data);
		stbi_image_free(data);

		outW = w; outH = h;
		return tex;
	}

	//--- 화면 픽셀 좌표에 그릴 사각형 하나 (위치3 + 법선3(안 씀) + uv2)
	GLuint make_quad()
	{
		float d[] = {
			-0.5f,-0.5f, 0.0f,  0,0,1,  0.0f, 0.0f,
			 0.5f,-0.5f, 0.0f,  0,0,1,  1.0f, 0.0f,
			 0.5f, 0.5f, 0.0f,  0,0,1,  1.0f, 1.0f,
			-0.5f,-0.5f, 0.0f,  0,0,1,  0.0f, 0.0f,
			 0.5f, 0.5f, 0.0f,  0,0,1,  1.0f, 1.0f,
			-0.5f, 0.5f, 0.0f,  0,0,1,  0.0f, 1.0f,
		};
		GLuint vao, vbo;
		glGenVertexArrays(1, &vao);
		glBindVertexArray(vao);
		glGenBuffers(1, &vbo);
		glBindBuffer(GL_ARRAY_BUFFER, vbo);
		glBufferData(GL_ARRAY_BUFFER, sizeof(d), d, GL_STATIC_DRAW);
		glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)0);
		glEnableVertexAttribArray(0);
		glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)(3 * sizeof(float)));
		glEnableVertexAttribArray(1);
		glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)(6 * sizeof(float)));
		glEnableVertexAttribArray(2);
		return vao;
	}
}

void titlemode::init()
{
	uiShader = new Shader("light_vertex.glsl", "light_fragment.glsl");
	pressStartTex = load_png("Resources/press.png", texW, texH);
	quadVAO = make_quad();
}

void titlemode::finish()
{
	delete uiShader;
	uiShader = nullptr;
}

void titlemode::update(GLFWwindow* window, float dt) {}

void titlemode::render()
{
	glClearColor(0.05f, 0.05f, 0.1f, 1.0f);
	glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
	glViewport(0, 0, width, height);

	uiShader->use();
	uiShader->setMat4("view", glm::mat4(1.0f));
	uiShader->setMat4("projection", glm::ortho(0.0f, (float)width, 0.0f, (float)height, -1.0f, 1.0f));
	uiShader->setInt("unlit", 1);
	uiShader->setBool("useTexture", true);
	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, pressStartTex);
	uiShader->setInt("outTexture", 0);

	glm::vec3 center(width * 0.5f, height * 0.5f, 0.0f);
	glm::mat4 model = glm::translate(glm::mat4(1.0f), center)
		* glm::scale(glm::mat4(1.0f), glm::vec3((float)texW, (float)texH, 1.0f));
	uiShader->setMat4("model", model);

	glDisable(GL_DEPTH_TEST);
	glBindVertexArray(quadVAO);
	glDrawArrays(GL_TRIANGLES, 0, 6);
	glEnable(GL_DEPTH_TEST);

	uiShader->setBool("useTexture", false);
}

void titlemode::KeyCallback(GLFWwindow* window, int key, int action)
{
	if (action == GLFW_PRESS)
		change_mode(new playmode());  // 아무 키 누르면 게임 시작
}