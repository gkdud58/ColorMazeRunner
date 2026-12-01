#include "Shader.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <GL/glew.h>
#include <gl/glm/glm.hpp>
#include <gl/glm/gtc/matrix_transform.hpp>

#include <cmath>
#include <vector>
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

#include <GL/glfw3.h>

namespace {
	const int MAX_LINE_LENGTH = 234;

	struct Vertex { float x, y, z; };
	struct Face { unsigned int v1, v2, v3; };

	GLuint texVao, texVbo;
	int texture_count;
	GLuint enemytexture;

	void read_newline(char* str) {
		char* pos;
		if ((pos = strchr(str, '\n')) != NULL)
			*pos = '\0';
	}

	void read_obj_file(const char* filename, Vertex** outVertices, size_t* outVertexCount, Face** outFaces, size_t* outFaceCount) {
	FILE* file;
	fopen_s(&file, filename, "r");
	if (!file) {
		perror("Error opening file");
		exit(EXIT_FAILURE);
	}

	char line[MAX_LINE_LENGTH];
	size_t vertexCount = 0, faceCount = 0;

	while (fgets(line, sizeof(line), file)) {
		read_newline(line);
		if (line[0] == 'v' && line[1] == ' ')
			vertexCount++;
		else if (line[0] == 'f' && line[1] == ' ')
			faceCount++;
	}
	fseek(file, 0, SEEK_SET);

	Vertex* vertices = (Vertex*)malloc(vertexCount * sizeof(Vertex));
	Face* faces = (Face*)malloc(faceCount * sizeof(Face));
	size_t vertexIndex = 0, faceIndex = 0;

	while (fgets(line, sizeof(line), file)) {
		read_newline(line);

		if (line[0] == 'v' && line[1] == ' ') {
			sscanf_s(line + 2, "%f %f %f", &vertices[vertexIndex].x,
				&vertices[vertexIndex].y, &vertices[vertexIndex].z);
			vertexIndex++;
		}
		else if (line[0] == 'f' && line[1] == ' ') {
			unsigned int v1 = 1, v2 = 1, v3 = 1, n1, n2, n3;
			int result = sscanf_s(line + 2, "%u//%u %u//%u %u//%u", &v1, &n1, &v2, &n2, &v3, &n3);
			if (result != 6)
				sscanf_s(line + 2, "%u %u %u", &v1, &v2, &v3);
			faces[faceIndex].v1 = v1 - 1;
			faces[faceIndex].v2 = v2 - 1;
			faces[faceIndex].v3 = v3 - 1;
			faceIndex++;
		}
	}
	fclose(file);

		*outVertices = vertices;
		*outVertexCount = vertexCount;
		*outFaces = faces;
		*outFaceCount = faceCount;
	}

	GLuint vao, vbo;
	int vertexCount;
}


void init_enemy() {
	Vertex* vertices; size_t objVertexCount;
	Face* faces; size_t faceCount;
	read_obj_file("cube.obj", &vertices, &objVertexCount, &faces, &faceCount);

	glm::vec3 offset(-0.5f, -0.5f, -0.5f);

	glm::vec3 centroid(0.0f);
	for (size_t i = 0; i < objVertexCount; i++)
		centroid += glm::vec3(vertices[i].x, vertices[i].y, vertices[i].z);
	centroid /= (float)objVertexCount;

	size_t n = faceCount * 3;
	GLfloat* data = (GLfloat*)malloc(n * 6 * sizeof(GLfloat));

	for (size_t i = 0; i < faceCount; i++) {
		unsigned int idx[3] = { faces[i].v1, faces[i].v2, faces[i].v3 };
		glm::vec3 p[3];
		for (int j = 0; j < 3; j++)
			p[j] = glm::vec3(vertices[idx[j]].x, vertices[idx[j]].y, vertices[idx[j]].z);

		glm::vec3 normal = glm::normalize(glm::cross(p[1] - p[0], p[2] - p[0]));
		glm::vec3 faceCenter = (p[0] + p[1] + p[2]) / 3.0f;
		if (glm::dot(normal, faceCenter - centroid) < 0.0f)
			normal = -normal;

		for (int j = 0; j < 3; j++) {
			glm::vec3 pos = p[j] + offset;
			size_t k = (i * 3 + j) * 6;
			data[k + 0] = pos.x; data[k + 1] = pos.y; data[k + 2] = pos.z;
			data[k + 3] = normal.x; data[k + 4] = normal.y; data[k + 5] = normal.z;
		}
	}
	free(vertices);
	free(faces);

	vertexCount = (int)n;

	glGenVertexArrays(1, &vao);
	glBindVertexArray(vao);
	glGenBuffers(1, &vbo);
	glBindBuffer(GL_ARRAY_BUFFER, vbo);
	glBufferData(GL_ARRAY_BUFFER, n * 6 * sizeof(GLfloat), data, GL_STATIC_DRAW);
	glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(GLfloat), (void*)0);                      // 위치
	glEnableVertexAttribArray(0);
	glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(GLfloat), (void*)(3 * sizeof(GLfloat)));  // 법선
	glEnableVertexAttribArray(1);

	free(data);
}


// ========================= 텍스쳐 매핑 하는 곳 =========================
void appendBox(std::vector<float>& verts, glm::vec3 center, glm::vec3 size, glm::vec2 uvOrigin, float texSize) {
	float hx = size.x * 0.5f, hy = size.y * 0.5f, hz = size.z * 0.5f;
	float w = size.x, h = size.y, d = size.z;
	float u = uvOrigin.x, v = uvOrigin.y;

	auto uvOf = [&](float px, float py, float pw, float ph) {
		float u0 = px / texSize, u1 = (px + pw) / texSize;
		float v0 = 1.0f - (py + ph) / texSize, v1 = 1.0f - py / texSize;
		return glm::vec4(u0, v0, u1, v1);
		};

	//--- 마크 스킨 표준 박스 UV 펼침 공식 (top/bottom/right/front/left/back)
	glm::vec4 topUV = uvOf(u + d, v, w, d);
	glm::vec4 botUV = uvOf(u + d + w, v, w, d);
	glm::vec4 rightUV = uvOf(u, v + d, d, h);
	glm::vec4 frontUV = uvOf(u + d, v + d, w, h);
	glm::vec4 leftUV = uvOf(u + d + w, v + d, d, h);
	glm::vec4 backUV = uvOf(u + 2 * d + w, v + d, w, h);

	auto quad = [&](glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d2, glm::vec4 uv) {
		float u0 = uv.x, v0 = uv.y, u1 = uv.z, v1 = uv.w;
		float tri[6][5] = {
			{ a.x,a.y,a.z, u0,v0 }, { b.x,b.y,b.z, u1,v0 }, { c.x,c.y,c.z, u1,v1 },
			{ a.x,a.y,a.z, u0,v0 }, { c.x,c.y,c.z, u1,v1 }, { d2.x,d2.y,d2.z, u0,v1 },
		};
		for (auto& row : tri)
			for (float f : row)
				verts.push_back(f);
		};

	glm::vec3 c = center;
	quad({ c.x - hx,c.y + hy,c.z - hz }, { c.x + hx,c.y + hy,c.z - hz }, { c.x + hx,c.y + hy,c.z + hz }, { c.x - hx,c.y + hy,c.z + hz }, topUV);   // +y
	quad({ c.x - hx,c.y - hy,c.z - hz }, { c.x + hx,c.y - hy,c.z - hz }, { c.x + hx,c.y - hy,c.z + hz }, { c.x - hx,c.y - hy,c.z + hz }, botUV);   // -y
	quad({ c.x - hx,c.y - hy,c.z - hz }, { c.x + hx,c.y - hy,c.z - hz }, { c.x + hx,c.y + hy,c.z - hz }, { c.x - hx,c.y + hy,c.z - hz }, frontUV); // -z (정면)
	quad({ c.x - hx,c.y - hy,c.z + hz }, { c.x + hx,c.y - hy,c.z + hz }, { c.x + hx,c.y + hy,c.z + hz }, { c.x - hx,c.y + hy,c.z + hz }, backUV);  // +z
	quad({ c.x - hx,c.y - hy,c.z - hz }, { c.x - hx,c.y - hy,c.z + hz }, { c.x - hx,c.y + hy,c.z + hz }, { c.x - hx,c.y + hy,c.z - hz }, rightUV); // -x
	quad({ c.x + hx,c.y - hy,c.z - hz }, { c.x + hx,c.y - hy,c.z + hz }, { c.x + hx,c.y + hy,c.z + hz }, { c.x + hx,c.y + hy,c.z - hz }, leftUV);  // +x
}



void init_enemy_texture(const char* textureFile) {
	const float TEX_SIZE = 64.0f;
	std::vector<float> verts;

	// 쌓아올림: 다리(0~12) + 몸통(12~24) + 머리(24~32)
	// 
	// 머리, 몸통
	appendBox(verts, glm::vec3(0, 27, 0), glm::vec3(8, 8, 8), glm::vec2(0, 0), TEX_SIZE);   // 머리
	appendBox(verts, glm::vec3(0, 17, 0), glm::vec3(8, 12, 4), glm::vec2(16, 16), TEX_SIZE); // 몸통

	// 팔
	appendBox(verts, glm::vec3(0, -7, 0), glm::vec3(4, 12, 4), glm::vec2(40, 16), TEX_SIZE); // 오른팔
	appendBox(verts, glm::vec3(0, -7, 0), glm::vec3(4, 12, 4), glm::vec2(32, 48), TEX_SIZE); // 왼팔
	// 다리
	appendBox(verts, glm::vec3(0, -6, 0), glm::vec3(4, 12, 4), glm::vec2(0, 16), TEX_SIZE);  // 오른다리
	appendBox(verts, glm::vec3(0, -6, 0), glm::vec3(4, 12, 4), glm::vec2(16, 48), TEX_SIZE); // 왼다리
	texture_count = (int)(verts.size() / 5);



	glGenVertexArrays(1, &texVao);
	glBindVertexArray(texVao);
	glGenBuffers(1, &texVbo);
	glBindBuffer(GL_ARRAY_BUFFER, texVbo);
	glBufferData(GL_ARRAY_BUFFER, verts.size() * sizeof(float), verts.data(), GL_STATIC_DRAW);
	glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 5 * sizeof(float), (void*)0);
	glEnableVertexAttribArray(0);
	glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 5 * sizeof(float), (void*)(3 * sizeof(float)));
	glEnableVertexAttribArray(1);



	int widthImage, heightImage, nrChannel;
	stbi_set_flip_vertically_on_load(true);
	unsigned char* imgData = stbi_load(textureFile, &widthImage, &heightImage, &nrChannel, 0);
	if (imgData == nullptr) {
		printf("텍스처 로드 실패: %s\n", textureFile);
		return;
	}
	GLenum format = GL_RGB;
	if (nrChannel == 4)
		format = GL_RGBA;

	glGenTextures(1, &enemytexture);
	glBindTexture(GL_TEXTURE_2D, enemytexture);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
	glTexImage2D(GL_TEXTURE_2D, 0, format, widthImage, heightImage, 0, format, GL_UNSIGNED_BYTE, imgData);

	stbi_image_free(imgData);
}






// ========================= 큐브 그리는 용도 / 큐브추가 여기서 =========================
const glm::vec3 ENEMY_COLOR = glm::vec3(1.0f, 0.8f, 0.8f);

void draw_enemy(Shader* shader) {
	glm::mat4 model = glm::translate(glm::mat4(1.0f), glm::vec3(5.0f, 0.5f, 110.0f))
		* glm::scale(glm::mat4(1.0f), glm::vec3(2.0f));
	shader->setMat4("model", model);
	shader->setVec3("objectColor", ENEMY_COLOR);
	glBindVertexArray(vao);
	glDrawArrays(GL_TRIANGLES, 0, vertexCount);
}



void draw_enemy_textured(Shader* shader) {

	const int PART_VERTS = 36;  //

	glm::mat4 base = glm::translate(glm::mat4(1.0f), glm::vec3(5.0f, 0.0f, 108.0f))
		* glm::rotate(glm::mat4(1.0f), glm::radians(180.0f), glm::vec3(0.0f, 1.0f, 0.0f))
		* glm::scale(glm::mat4(1.0f), glm::vec3(0.08f));

	shader->setFloat("texScale", 1.0f);
	shader->setInt("outTexture", 0);
	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, enemytexture);
	glBindVertexArray(texVao);

	//머리, 몸통
	shader->setMat4("modelTransform", base);
	glDrawArrays(GL_TRIANGLES, 0, PART_VERTS * 2);

	//팔
	float armLift = 80.0f;

	glm::mat4 rightArm = base
		* glm::translate(glm::mat4(1.0f), glm::vec3(-6, 23, 0))   // 어깨 위치
		* glm::rotate(glm::mat4(1.0f), glm::radians(armLift), glm::vec3(1, 0, 0));
	shader->setMat4("modelTransform", rightArm);
	glDrawArrays(GL_TRIANGLES, PART_VERTS * 2, PART_VERTS);
	glm::mat4 leftArm = base
		* glm::translate(glm::mat4(1.0f), glm::vec3(6, 23, 0))
		* glm::rotate(glm::mat4(1.0f), glm::radians(armLift), glm::vec3(1, 0, 0));
	shader->setMat4("modelTransform", leftArm);
	glDrawArrays(GL_TRIANGLES, PART_VERTS * 3, PART_VERTS);


	float legSwing = sin((float)glfwGetTime() * 4.0f) * 30.0f;
	glm::mat4 rightLeg = base
		* glm::translate(glm::mat4(1.0f), glm::vec3(-2, 12, 0))   // 엉덩이 위치
		* glm::rotate(glm::mat4(1.0f), glm::radians(legSwing), glm::vec3(1, 0, 0));
	shader->setMat4("modelTransform", rightLeg);
	glDrawArrays(GL_TRIANGLES, PART_VERTS * 4, PART_VERTS);
	glm::mat4 leftLeg = base
		* glm::translate(glm::mat4(1.0f), glm::vec3(2, 12, 0))
		* glm::rotate(glm::mat4(1.0f), glm::radians(-legSwing), glm::vec3(1, 0, 0));
	shader->setMat4("modelTransform", leftLeg);
	glDrawArrays(GL_TRIANGLES, PART_VERTS * 5, PART_VERTS);
}