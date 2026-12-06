#include "paint.h"

#include "Shader.h"
#include "stb_image.h"

#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <vector>
#include <GL/glew.h>
#include <GL/glfw3.h>
#include <gl/glm/glm.hpp>
#include <gl/glm/gtc/matrix_transform.hpp>

namespace {

	const int countPaint = 300; // countPaint만큼 출력됨
	const float surfacePos = 0.03f; 
	const float minSize = 0.7f;
	const float maxSize = 1.3f;
	const int texture = 3; // 텍스쳐 종류 3가지

	struct Paint {
		glm::mat4 model;
		glm::vec3 color;
		GLuint tex;
	};

	std::vector<Paint> paints;
	GLuint paintTex[texture] = {0,0,0};
	GLuint paintVao, paintVbo;



	float randRange(float a, float b) {
		return a + (b - a) * (rand() / (float)RAND_MAX);
	}



	GLuint loadTexture(const char* filename) {
		int w, h, ch;
		stbi_set_flip_vertically_on_load(true);
		unsigned char* imgData = stbi_load(filename, &w, &h, &ch, 0);
		if (!imgData) {
			printf("텍스처 로드 실패: %s\n", filename);
			return 0;
		}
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
		glTexImage2D(GL_TEXTURE_2D, 0, format, w, h, 0, format, GL_UNSIGNED_BYTE, imgData);
		stbi_image_free(imgData);
		return tex;
	}

	void makeQuad() {
		float d[] = {
			-0.5f, -0.5f, 0.0f,  0,0,1,  0.0f, 0.0f,
			 0.5f, -0.5f, 0.0f,  0,0,1,  1.0f, 0.0f,
			 0.5f,  0.5f, 0.0f,  0,0,1,  1.0f, 1.0f,
			-0.5f, -0.5f, 0.0f,  0,0,1,  0.0f, 0.0f,
			 0.5f,  0.5f, 0.0f,  0,0,1,  1.0f, 1.0f,
			-0.5f,  0.5f, 0.0f,  0,0,1,  0.0f, 1.0f,
		};

		glGenVertexArrays(1, &paintVao);
		glBindVertexArray(paintVao);
		glGenBuffers(1, &paintVbo);
		glBindBuffer(GL_ARRAY_BUFFER, paintVbo);
		glBufferData(GL_ARRAY_BUFFER, sizeof(d), d, GL_STATIC_DRAW);
		glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)0);
		glEnableVertexAttribArray(0);
		glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)(3 * sizeof(float)));
		glEnableVertexAttribArray(1);
		glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)(6 * sizeof(float)));
		glEnableVertexAttribArray(2);
	}
}

void init_decals()
{
	makeQuad();
	paintTex[0] = loadTexture("Resources/paint1.png");
	paintTex[1] = loadTexture("Resources/paint2.png");
	paintTex[2] = loadTexture("Resources/paint3.png");
}

void spawn_decal(const glm::vec3& pos, const glm::vec3& normal, const glm::vec3& color)
{
	if ((int)paints.size() >= countPaint)
		paints.erase(paints.begin());  //--- 가장 오래된 것부터 지움 (bullet.cpp와 같은 방식)

	glm::vec3 n = glm::normalize(normal);

	//--- 법선에 수직인 두 축을 만들어서 사각형이 벽 표면을 바라보게 함 (gun.cpp의 makeBox와 같은 방식)
	glm::vec3 u(1, 0, 0);
	if (fabs(n.y) < 0.9f)
		u = glm::normalize(glm::cross(glm::vec3(0, 1, 0), n));
	glm::vec3 v = glm::cross(n, u);

	glm::mat4 basis(1.0f);
	basis[0] = glm::vec4(u, 0.0f);
	basis[1] = glm::vec4(v, 0.0f);
	basis[2] = glm::vec4(n, 0.0f);

	float angle = randRange(0.0f, 6.28318f);
	float size = randRange(minSize, maxSize);

	glm::mat4 model = glm::translate(glm::mat4(1.0f), pos + n * surfacePos);
	model = model * basis;
	model = glm::rotate(model, angle, glm::vec3(0, 0, 1));
	model = glm::scale(model, glm::vec3(size, size, 1.0f));

	Paint dec;
	dec.model = model;
	dec.color = color;
	dec.tex = paintTex[rand() % texture];
	paints.push_back(dec);
}

void remove_decals_in_box(const glm::vec3& center, const glm::vec3& half)
{
	glm::vec3 h = half + glm::vec3(0.3f);  //--- 벽 표면에 살짝 떠 있는 물감까지
	for (size_t i = 0; i < paints.size();) {
		glm::vec3 p = glm::vec3(paints[i].model[3]);
		if (fabsf(p.x - center.x) <= h.x && fabsf(p.y - center.y) <= h.y && fabsf(p.z - center.z) <= h.z) {
			paints.erase(paints.begin() + i);
			continue;
		}
		i++;
	}
}

void draw_decals(Shader* shader)
{
	if (paints.empty())
		return;

	shader->setBool("useTexture", true);
	shader->setInt("unlit", 1);  //--- 물감이라 조명 영향 없이 고른 색 그대로
	shader->setInt("outTexture", 0);
	glActiveTexture(GL_TEXTURE0);

	glBindVertexArray(paintVao);
	for (const Paint& d : paints) {
		glBindTexture(GL_TEXTURE_2D, d.tex);
		shader->setMat4("model", d.model);
		shader->setVec3("objectColor", d.color);
		glDrawArrays(GL_TRIANGLES, 0, 6);
	}

	shader->setInt("unlit", 0);
	shader->setBool("useTexture", false);
}

