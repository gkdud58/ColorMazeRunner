#include "scope.h"

#include "Shader.h"
#include "Camera.h"

#include <cstdio>
#include <GL/glew.h>
#include <GL/glfw3.h>
#include <gl/glm/glm.hpp>
#include <gl/glm/gtc/matrix_transform.hpp>

namespace {
	//====================== 렌즈 조절은 여기서 ======================
	const int   LENS_TEX_SIZE = 768;        //--- 렌즈 텍스처 해상도 (정사각형, 클수록 선명하지만 느려짐)
	const float LENS_FOV = 15.0f;           //--- 렌즈 안쪽 확대 정도 (작을수록 많이 확대)
	const float LENS_RADIUS_RATIO = 0.28f;  //--- 화면 높이 대비 렌즈 원 반지름

	GLuint fbo = 0, fboTex = 0, fboDepth = 0;
	GLuint quadVao = 0, quadVbo = 0;
	Shader* lensShader = nullptr;

	//--- 화면에 그릴 사각형 하나: 위치(2) + uv(2). model 행렬로 위치/크기를 맞춘다.
	void makeQuad()
	{
		float d[] = {
			-1.0f, -1.0f,  0.0f, 0.0f,
			 1.0f, -1.0f,  1.0f, 0.0f,
			 1.0f,  1.0f,  1.0f, 1.0f,
			-1.0f, -1.0f,  0.0f, 0.0f,
			 1.0f,  1.0f,  1.0f, 1.0f,
			-1.0f,  1.0f,  0.0f, 1.0f,
		};
		glGenVertexArrays(1, &quadVao);
		glBindVertexArray(quadVao);
		glGenBuffers(1, &quadVbo);
		glBindBuffer(GL_ARRAY_BUFFER, quadVbo);
		glBufferData(GL_ARRAY_BUFFER, sizeof(d), d, GL_STATIC_DRAW);
		glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)0);
		glEnableVertexAttribArray(0);
		glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)(2 * sizeof(float)));
		glEnableVertexAttribArray(1);
	}
}

void init_scope()
{
	makeQuad();
	lensShader = new Shader("scope_vertex.glsl", "scope_fragment.glsl");

	glGenFramebuffers(1, &fbo);
	glBindFramebuffer(GL_FRAMEBUFFER, fbo);

	glGenTextures(1, &fboTex);
	glBindTexture(GL_TEXTURE_2D, fboTex);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, LENS_TEX_SIZE, LENS_TEX_SIZE, 0, GL_RGB, GL_UNSIGNED_BYTE, nullptr);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, fboTex, 0);

	glGenRenderbuffers(1, &fboDepth);
	glBindRenderbuffer(GL_RENDERBUFFER, fboDepth);
	glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, LENS_TEX_SIZE, LENS_TEX_SIZE);
	glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, fboDepth);

	if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
		printf("스코프 렌즈 프레임버퍼 생성 실패\n");

	glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void draw_scopelens(SceneDrawFn drawScene, const Camera* camera, int screenW, int screenH, float aimAmount)
{
	//--- 1) 렌즈 텍스처에 장면을 확대된 FOV로 한 번 더 그린다
	glBindFramebuffer(GL_FRAMEBUFFER, fbo);
	glViewport(0, 0, LENS_TEX_SIZE, LENS_TEX_SIZE);
	glClearColor(0.5f, 0.7f, 1.0f, 1.0f);
	glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

	glm::mat4 view = camera->viewMatrix();
	glm::mat4 projection = glm::perspective(glm::radians(LENS_FOV), 1.0f, 0.01f, 200.0f);
	drawScene(view, projection);

	glBindFramebuffer(GL_FRAMEBUFFER, 0);
	glViewport(0, 0, screenW, screenH);

	//--- 2) 그 텍스처를 화면 가운데 원 안에 뒤집어서(반전) 띄운다
	float radius = screenH * LENS_RADIUS_RATIO * aimAmount;
	glm::vec3 center(screenW * 0.5f, screenH * 0.5f, 0.0f);

	glDisable(GL_DEPTH_TEST);
	lensShader->use();
	lensShader->setMat4("view", glm::mat4(1.0f));
	lensShader->setMat4("projection", glm::ortho(0.0f, (float)screenW, 0.0f, (float)screenH, -1.0f, 1.0f));
	glm::mat4 model = glm::translate(glm::mat4(1.0f), center) * glm::scale(glm::mat4(1.0f), glm::vec3(radius, radius, 1.0f));
	lensShader->setMat4("model", model);
	lensShader->setInt("lensTex", 0);
	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, fboTex);

	glBindVertexArray(quadVao);
	glDrawArrays(GL_TRIANGLES, 0, 6);
	glEnable(GL_DEPTH_TEST);
}