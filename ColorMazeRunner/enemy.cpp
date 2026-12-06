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

	GLuint zombieVao, zombieVbo; int zombieVertCount;
	GLuint criperVao, criperVbo; int criperVertCount;
	GLuint endermanVao, endermanVbo; int endermanVertCount;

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
	read_obj_file("obj/cube.obj", &vertices, &objVertexCount, &faces, &faceCount);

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
void appendBox(std::vector<float>& verts, glm::vec3 center, glm::vec3 size, glm::vec2 uvOrigin, float texW, float texH) {
	float hx = size.x * 0.5f, hy = size.y * 0.5f, hz = size.z * 0.5f;
	float w = size.x, h = size.y, d = size.z;
	float u = uvOrigin.x, v = uvOrigin.y;

	auto uvOf = [&](float px, float py, float pw, float ph) {
		float u0 = px / texW, u1 = (px + pw) / texW;
		float v0 = 1.0f - (py + ph) / texH, v1 = 1.0f - py / texH;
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

//--- 엔더맨/크리퍼 템플릿처럼 "십자 모양 전개도"(위/왼쪽/정면/오른쪽/뒤/아래가 4x3 칸)로 그려진 이미지용
void appendBoxCross(std::vector<float>& verts, glm::vec3 center, glm::vec3 size,
	glm::vec2 crossOrigin, glm::vec2 crossSize, float texW, float texH) {
	float hx = size.x * 0.5f, hy = size.y * 0.5f, hz = size.z * 0.5f;
	float cx = crossOrigin.x, cy = crossOrigin.y;
	float cw = crossSize.x / 4.0f;  // 칸 하나 가로
	float ch = crossSize.y / 3.0f;  // 칸 하나 세로

	auto cellUV = [&](int col, int row) {
		float px = cx + col * cw, py = cy + row * ch;
		float u0 = px / texW, u1 = (px + cw) / texW;
		float v0 = 1.0f - (py + ch) / texH, v1 = 1.0f - py / texH;
		return glm::vec4(u0, v0, u1, v1);
		};

	glm::vec4 topUV = cellUV(1, 0);
	glm::vec4 leftUV = cellUV(0, 1);
	glm::vec4 frontUV = cellUV(1, 1);
	glm::vec4 rightUV = cellUV(2, 1);
	glm::vec4 backUV = cellUV(3, 1);
	glm::vec4 botUV = cellUV(1, 2);

	auto quad = [&](glm::vec3 a, glm::vec3 b, glm::vec3 c2, glm::vec3 d2, glm::vec4 uv) {
		float u0 = uv.x, v0 = uv.y, u1 = uv.z, v1 = uv.w;
		float tri[6][5] = {
			{ a.x,a.y,a.z, u0,v0 }, { b.x,b.y,b.z, u1,v0 }, { c2.x,c2.y,c2.z, u1,v1 },
			{ a.x,a.y,a.z, u0,v0 }, { c2.x,c2.y,c2.z, u1,v1 }, { d2.x,d2.y,d2.z, u0,v1 },
		};
		for (auto& row : tri)
			for (float f : row)
				verts.push_back(f);
		};

	glm::vec3 c = center;
	quad({ c.x - hx,c.y + hy,c.z - hz }, { c.x + hx,c.y + hy,c.z - hz }, { c.x + hx,c.y + hy,c.z + hz }, { c.x - hx,c.y + hy,c.z + hz }, topUV);
	quad({ c.x - hx,c.y - hy,c.z - hz }, { c.x + hx,c.y - hy,c.z - hz }, { c.x + hx,c.y - hy,c.z + hz }, { c.x - hx,c.y - hy,c.z + hz }, botUV);
	quad({ c.x - hx,c.y - hy,c.z - hz }, { c.x + hx,c.y - hy,c.z - hz }, { c.x + hx,c.y + hy,c.z - hz }, { c.x - hx,c.y + hy,c.z - hz }, frontUV);
	quad({ c.x - hx,c.y - hy,c.z + hz }, { c.x + hx,c.y - hy,c.z + hz }, { c.x + hx,c.y + hy,c.z + hz }, { c.x - hx,c.y + hy,c.z + hz }, backUV);
	quad({ c.x - hx,c.y - hy,c.z - hz }, { c.x - hx,c.y - hy,c.z + hz }, { c.x - hx,c.y + hy,c.z + hz }, { c.x - hx,c.y + hy,c.z - hz }, leftUV);
	quad({ c.x + hx,c.y - hy,c.z - hz }, { c.x + hx,c.y - hy,c.z + hz }, { c.x + hx,c.y + hy,c.z + hz }, { c.x + hx,c.y + hy,c.z - hz }, rightUV);
}

//--- 템플릿의 평평한 조각(몸통/팔다리) 하나를 큐브 6면에 그대로(똑같이) 입힘
void appendBoxFlat(std::vector<float>& verts, glm::vec3 center, glm::vec3 size,
	glm::vec2 uvPixelMin, glm::vec2 uvPixelMax, float texW, float texH) {
	float hx = size.x * 0.5f, hy = size.y * 0.5f, hz = size.z * 0.5f;
	float u0 = uvPixelMin.x / texW, u1 = uvPixelMax.x / texW;
	float v0 = 1.0f - uvPixelMax.y / texH, v1 = 1.0f - uvPixelMin.y / texH;

	auto quad = [&](glm::vec3 a, glm::vec3 b, glm::vec3 c2, glm::vec3 d2) {
		float tri[6][5] = {
			{ a.x,a.y,a.z, u0,v0 }, { b.x,b.y,b.z, u1,v0 }, { c2.x,c2.y,c2.z, u1,v1 },
			{ a.x,a.y,a.z, u0,v0 }, { c2.x,c2.y,c2.z, u1,v1 }, { d2.x,d2.y,d2.z, u0,v1 },
		};
		for (auto& row : tri)
			for (float f : row)
				verts.push_back(f);
		};

	glm::vec3 c = center;
	quad({ c.x - hx,c.y + hy,c.z - hz }, { c.x + hx,c.y + hy,c.z - hz }, { c.x + hx,c.y + hy,c.z + hz }, { c.x - hx,c.y + hy,c.z + hz }); // 위
	quad({ c.x - hx,c.y - hy,c.z - hz }, { c.x + hx,c.y - hy,c.z - hz }, { c.x + hx,c.y - hy,c.z + hz }, { c.x - hx,c.y - hy,c.z + hz }); // 아래
	quad({ c.x - hx,c.y - hy,c.z - hz }, { c.x + hx,c.y - hy,c.z - hz }, { c.x + hx,c.y + hy,c.z - hz }, { c.x - hx,c.y + hy,c.z - hz }); // 정면
	quad({ c.x - hx,c.y - hy,c.z + hz }, { c.x + hx,c.y - hy,c.z + hz }, { c.x + hx,c.y + hy,c.z + hz }, { c.x - hx,c.y + hy,c.z + hz }); // 뒤
	quad({ c.x - hx,c.y - hy,c.z - hz }, { c.x - hx,c.y - hy,c.z + hz }, { c.x - hx,c.y + hy,c.z + hz }, { c.x - hx,c.y + hy,c.z - hz }); // 왼쪽
	quad({ c.x + hx,c.y - hy,c.z - hz }, { c.x + hx,c.y - hy,c.z + hz }, { c.x + hx,c.y + hy,c.z + hz }, { c.x + hx,c.y + hy,c.z - hz }); // 오른쪽
}

//--- 원본 도안에서 6면 조각을 각각 직접 잘라 큐브 6면에 그대로 붙임 (면마다 다른 그림)
void appendBoxFaces(std::vector<float>& verts, glm::vec3 center, glm::vec3 size,
	glm::vec4 topPx, glm::vec4 botPx, glm::vec4 leftPx, glm::vec4 frontPx, glm::vec4 rightPx, glm::vec4 backPx,
	float texW, float texH) {
	float hx = size.x * 0.5f, hy = size.y * 0.5f, hz = size.z * 0.5f;

	auto uvOf = [&](glm::vec4 px) {
		float u0 = px.x / texW, u1 = px.z / texW;
		float v0 = 1.0f - px.w / texH, v1 = 1.0f - px.y / texH;
		return glm::vec4(u0, v0, u1, v1);
		};

	auto quad = [&](glm::vec3 a, glm::vec3 b, glm::vec3 c2, glm::vec3 d2, glm::vec4 uv) {
		float u0 = uv.x, v0 = uv.y, u1 = uv.z, v1 = uv.w;
		float tri[6][5] = {
			{ a.x,a.y,a.z, u0,v0 }, { b.x,b.y,b.z, u1,v0 }, { c2.x,c2.y,c2.z, u1,v1 },
			{ a.x,a.y,a.z, u0,v0 }, { c2.x,c2.y,c2.z, u1,v1 }, { d2.x,d2.y,d2.z, u0,v1 },
		};
		for (auto& row : tri)
			for (float f : row)
				verts.push_back(f);
		};

	glm::vec3 c = center;
	quad({ c.x - hx,c.y + hy,c.z - hz }, { c.x + hx,c.y + hy,c.z - hz }, { c.x + hx,c.y + hy,c.z + hz }, { c.x - hx,c.y + hy,c.z + hz }, uvOf(topPx));
	quad({ c.x - hx,c.y - hy,c.z - hz }, { c.x + hx,c.y - hy,c.z - hz }, { c.x + hx,c.y - hy,c.z + hz }, { c.x - hx,c.y - hy,c.z + hz }, uvOf(botPx));
	quad({ c.x - hx,c.y - hy,c.z - hz }, { c.x + hx,c.y - hy,c.z - hz }, { c.x + hx,c.y + hy,c.z - hz }, { c.x - hx,c.y + hy,c.z - hz }, uvOf(frontPx));
	quad({ c.x - hx,c.y - hy,c.z + hz }, { c.x + hx,c.y - hy,c.z + hz }, { c.x + hx,c.y + hy,c.z + hz }, { c.x - hx,c.y + hy,c.z + hz }, uvOf(backPx));
	quad({ c.x - hx,c.y - hy,c.z - hz }, { c.x - hx,c.y - hy,c.z + hz }, { c.x - hx,c.y + hy,c.z + hz }, { c.x - hx,c.y + hy,c.z - hz }, uvOf(leftPx));
	quad({ c.x + hx,c.y - hy,c.z - hz }, { c.x + hx,c.y - hy,c.z + hz }, { c.x + hx,c.y + hy,c.z + hz }, { c.x + hx,c.y + hy,c.z - hz }, uvOf(rightPx));
}

//--- 원본 도안에서 좌/정면/우/뒤 4조각을 각각 붙임 (위/아래는 정면 재사용, 몸통용)
void appendBoxSides(std::vector<float>& verts, glm::vec3 center, glm::vec3 size,
	glm::vec4 leftPx, glm::vec4 frontPx, glm::vec4 rightPx, glm::vec4 backPx,
	float texW, float texH) {
	appendBoxFaces(verts, center, size, frontPx, frontPx, leftPx, frontPx, rightPx, backPx, texW, texH);
}



void init_zombie_texture(const char* textureFile, GLuint& outTexture) {

	int widthImage, heightImage, nrChannel;
	stbi_set_flip_vertically_on_load(true);
	unsigned char* imgData = stbi_load(textureFile, &widthImage, &heightImage, &nrChannel, 0);
	if (imgData == nullptr) {
		printf("텍스처 로드 실패: %s\n", textureFile);
		return;
	}


	float texW = (float)widthImage;
	float texH = (float)heightImage;


	std::vector<float> verts;

	appendBox(verts, glm::vec3(0, 26, 0), glm::vec3(8, 8, 8), glm::vec2(0, 0), texW, texH);
	appendBox(verts, glm::vec3(0, 16, 0), glm::vec3(8, 12, 4), glm::vec2(16, 16), texW, texH);
	appendBox(verts, glm::vec3(0, -7, 0), glm::vec3(4, 12, 4), glm::vec2(40, 16), texW, texH);
	appendBox(verts, glm::vec3(0, -7, 0), glm::vec3(4, 12, 4), glm::vec2(32, 48), texW, texH);
	appendBox(verts, glm::vec3(0, -6, 0), glm::vec3(4, 12, 4), glm::vec2(0, 16), texW, texH);
	appendBox(verts, glm::vec3(0, -6, 0), glm::vec3(4, 12, 4), glm::vec2(16, 48), texW, texH);
	zombieVertCount = (int)(verts.size() / 5);

	glGenVertexArrays(1, &zombieVao);
	glBindVertexArray(zombieVao);
	glGenBuffers(1, &zombieVbo);
	glBindBuffer(GL_ARRAY_BUFFER, zombieVbo);
	glBufferData(GL_ARRAY_BUFFER, verts.size() * sizeof(float), verts.data(), GL_STATIC_DRAW);
	glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 5 * sizeof(float), (void*)0);
	glEnableVertexAttribArray(0);
	glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 5 * sizeof(float), (void*)(3 * sizeof(float)));
	glEnableVertexAttribArray(1);



	GLenum format = GL_RGB;
	if (nrChannel == 4)
		format = GL_RGBA;

	glGenTextures(1, &outTexture);
	glBindTexture(GL_TEXTURE_2D, outTexture);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
	glTexImage2D(GL_TEXTURE_2D, 0, format, widthImage, heightImage, 0, format, GL_UNSIGNED_BYTE, imgData);

	stbi_image_free(imgData);
}

void init_criper_texture(const char* textureFile, GLuint& outTexture) {

	int widthImage, heightImage, nrChannel;
	stbi_set_flip_vertically_on_load(true);
	unsigned char* imgData = stbi_load(textureFile, &widthImage, &heightImage, &nrChannel, 0);
	if (imgData == nullptr) {
		printf("텍스처 로드 실패: %s\n", textureFile);
		return;
	}


	float texW = (float)widthImage;
	float texH = (float)heightImage;


	std::vector<float> verts;

	//--- 원본 criper.png 도안을 직접 사용: 머리 6면/몸통 4면/다리 4개 각각 자기 조각으로
	appendBoxFaces(verts, glm::vec3(0, 22, 0), glm::vec3(8, 8, 8),
		glm::vec4(280, 30, 400, 150),    // 위
		glm::vec4(280, 430, 400, 550),   // 아래
		glm::vec4(70, 230, 200, 360),    // 왼쪽
		glm::vec4(205, 215, 485, 455),   // 정면(눈+입 여백 더 넓힘)
		glm::vec4(680, 230, 800, 360),   // 오른쪽
		glm::vec4(470, 230, 600, 360),   // 뒤
		texW, texH);                     // 머리 (정육면체로)

	appendBoxSides(verts, glm::vec3(0, 12, 0), glm::vec3(8, 12, 6),
		glm::vec4(951, 233, 1094, 492),   // 왼쪽
		glm::vec4(1094, 233, 1238, 492),  // 정면
		glm::vec4(1238, 233, 1382, 492),  // 오른쪽
		glm::vec4(1382, 233, 1526, 492),  // 뒤
		texW, texH);                      // 몸통 (좌우 조각 비율에 맞춰 depth를 4->6으로 늘림)

	//--- "다리 조각"이라 생각했던 영역이 실은 미니 얼굴 십자 모양이라 지저분하게 나옴 -> 몸통의 깨끗한 초록 질감 재사용
	appendBoxFlat(verts, glm::vec3(2.5f, 3, 2.5f), glm::vec3(4, 6, 4), glm::vec2(960, 250), glm::vec2(1060, 350), texW, texH);   // 다리1
	appendBoxFlat(verts, glm::vec3(-2.5f, 3, 2.5f), glm::vec3(4, 6, 4), glm::vec2(1100, 250), glm::vec2(1200, 350), texW, texH); // 다리2
	appendBoxFlat(verts, glm::vec3(2.5f, 3, -2.5f), glm::vec3(4, 6, 4), glm::vec2(1240, 250), glm::vec2(1340, 350), texW, texH); // 다리3
	appendBoxFlat(verts, glm::vec3(-2.5f, 3, -2.5f), glm::vec3(4, 6, 4), glm::vec2(1380, 250), glm::vec2(1480, 350), texW, texH);// 다리4
	criperVertCount = (int)(verts.size() / 5);

	glGenVertexArrays(1, &criperVao);
	glBindVertexArray(criperVao);
	glGenBuffers(1, &criperVbo);
	glBindBuffer(GL_ARRAY_BUFFER, criperVbo);
	glBufferData(GL_ARRAY_BUFFER, verts.size() * sizeof(float), verts.data(), GL_STATIC_DRAW);
	glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 5 * sizeof(float), (void*)0);
	glEnableVertexAttribArray(0);
	glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 5 * sizeof(float), (void*)(3 * sizeof(float)));
	glEnableVertexAttribArray(1);



	GLenum format = GL_RGB;
	if (nrChannel == 4)
		format = GL_RGBA;

	glGenTextures(1, &outTexture);
	glBindTexture(GL_TEXTURE_2D, outTexture);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
	glTexImage2D(GL_TEXTURE_2D, 0, format, widthImage, heightImage, 0, format, GL_UNSIGNED_BYTE, imgData);

	stbi_image_free(imgData);
}

void init_enderman_texture(const char* textureFile, GLuint& outTexture) {

	int widthImage, heightImage, nrChannel;
	stbi_set_flip_vertically_on_load(true);
	unsigned char* imgData = stbi_load(textureFile, &widthImage, &heightImage, &nrChannel, 0);
	if (imgData == nullptr) {
		printf("텍스처 로드 실패: %s\n", textureFile);
		return;
	}


	float texW = (float)widthImage;
	float texH = (float)heightImage;


	std::vector<float> verts;

	//--- 압축 아틀라스(좀비와 같은 방식) 전용 enderman_simple.png 사용
	appendBox(verts, glm::vec3(0, 46, 0), glm::vec3(8, 8, 8), glm::vec2(0, 0), texW, texH);      // 머리
	appendBox(verts, glm::vec3(0, 36, 0), glm::vec3(8, 12, 4), glm::vec2(16, 16), texW, texH);   // 몸통
	appendBox(verts, glm::vec3(-5, 27, 0), glm::vec3(2, 30, 2), glm::vec2(40, 16), texW, texH);  // 오른팔
	appendBox(verts, glm::vec3(5, 27, 0), glm::vec3(2, 30, 2), glm::vec2(40, 16), texW, texH);   // 왼팔
	appendBox(verts, glm::vec3(-2, 15, 0), glm::vec3(2, 30, 2), glm::vec2(0, 16), texW, texH);   // 오른다리
	appendBox(verts, glm::vec3(2, 15, 0), glm::vec3(2, 30, 2), glm::vec2(0, 16), texW, texH);    // 왼다리
	endermanVertCount = (int)(verts.size() / 5);

	glGenVertexArrays(1, &endermanVao);
	glBindVertexArray(endermanVao);
	glGenBuffers(1, &endermanVbo);
	glBindBuffer(GL_ARRAY_BUFFER, endermanVbo);
	glBufferData(GL_ARRAY_BUFFER, verts.size() * sizeof(float), verts.data(), GL_STATIC_DRAW);
	glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 5 * sizeof(float), (void*)0);
	glEnableVertexAttribArray(0);
	glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 5 * sizeof(float), (void*)(3 * sizeof(float)));
	glEnableVertexAttribArray(1);



	GLenum format = GL_RGB;
	if (nrChannel == 4)
		format = GL_RGBA;

	glGenTextures(1, &outTexture);
	glBindTexture(GL_TEXTURE_2D, outTexture);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
	glTexImage2D(GL_TEXTURE_2D, 0, format, widthImage, heightImage, 0, format, GL_UNSIGNED_BYTE, imgData);

	stbi_image_free(imgData);
}


// 텍스쳐 입히는 코드
void bind_texture(Shader* shader, GLuint texture) {
	shader->setFloat("texScale", 1.0f);
	shader->setInt("outTexture", 0);
	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, texture);
}


// ========================= 큐브 그리는 용도 / 큐브추가 여기서 =========================
void draw_zombie_textured(Shader* shader, glm::vec3 worldPos, float facingDeg) {
	const int PART_VERTS = 36;

	glm::mat4 base = glm::translate(glm::mat4(1.0f), worldPos)
		* glm::rotate(glm::mat4(1.0f), glm::radians(facingDeg), glm::vec3(0.0f, 1.0f, 0.0f))
		* glm::scale(glm::mat4(1.0f), glm::vec3(0.13f));

	glBindVertexArray(zombieVao);

	//머리, 몸통
	shader->setMat4("modelTransform", base);
	glDrawArrays(GL_TRIANGLES, 0, PART_VERTS * 2);

	//팔
	float armLift = 80.0f;
	glm::mat4 rightArm = base
		* glm::translate(glm::mat4(1.0f), glm::vec3(-6, 21, 0))
		* glm::rotate(glm::mat4(1.0f), glm::radians(armLift), glm::vec3(1, 0, 0));
	shader->setMat4("modelTransform", rightArm);
	glDrawArrays(GL_TRIANGLES, PART_VERTS * 2, PART_VERTS);
	glm::mat4 leftArm = base
		* glm::translate(glm::mat4(1.0f), glm::vec3(6, 21, 0))
		* glm::rotate(glm::mat4(1.0f), glm::radians(armLift), glm::vec3(1, 0, 0));
	shader->setMat4("modelTransform", leftArm);
	glDrawArrays(GL_TRIANGLES, PART_VERTS * 3, PART_VERTS);

	//다리
	float legSwing = sin((float)glfwGetTime() * 4.0f) * 30.0f;
	glm::mat4 rightLeg = base
		* glm::translate(glm::mat4(1.0f), glm::vec3(-2, 11, 0))
		* glm::rotate(glm::mat4(1.0f), glm::radians(legSwing), glm::vec3(1, 0, 0));
	shader->setMat4("modelTransform", rightLeg);
	glDrawArrays(GL_TRIANGLES, PART_VERTS * 4, PART_VERTS);
	glm::mat4 leftLeg = base
		* glm::translate(glm::mat4(1.0f), glm::vec3(2, 11, 0))
		* glm::rotate(glm::mat4(1.0f), glm::radians(-legSwing), glm::vec3(1, 0, 0));
	shader->setMat4("modelTransform", leftLeg);
	glDrawArrays(GL_TRIANGLES, PART_VERTS * 5, PART_VERTS);
}

//--- pivot을 기준으로 X축으로 swing도만큼 회전시키는 다리 하나 그리기 (다리 윗부분 = 엉덩이 관절)
void drawLegPart(Shader* shader, GLuint vao, const glm::mat4& base, int partIndex, int partVerts, glm::vec3 pivot, float swingDeg) {
	glm::mat4 legXform = glm::translate(glm::mat4(1.0f), pivot)
		* glm::rotate(glm::mat4(1.0f), glm::radians(swingDeg), glm::vec3(1.0f, 0.0f, 0.0f))
		* glm::translate(glm::mat4(1.0f), -pivot);
	shader->setMat4("modelTransform", base * legXform);
	glBindVertexArray(vao);
	glDrawArrays(GL_TRIANGLES, partVerts * partIndex, partVerts);
}

// 크리퍼
void draw_criper_textured(Shader* shader, glm::vec3 worldPos, float facingDeg) {
	const int PART_VERTS = 36;

	glm::mat4 base = glm::translate(glm::mat4(1.0f), worldPos)
		* glm::rotate(glm::mat4(1.0f), glm::radians(facingDeg), glm::vec3(0.0f, 1.0f, 0.0f))
		* glm::scale(glm::mat4(1.0f), glm::vec3(0.13f));

	//--- 머리 + 몸통
	glBindVertexArray(criperVao);
	shader->setMat4("modelTransform", base);
	glDrawArrays(GL_TRIANGLES, 0, PART_VERTS * 2);

	//--- 다리 4개: 사족보행처럼 대각선으로 마주보는 다리끼리 같이 움직임
	//--- 다리 중심(로컬): 1=(2.5,3,2.5) 뒤오른, 2=(-2.5,3,2.5) 뒤왼, 3=(2.5,3,-2.5) 앞오른, 4=(-2.5,3,-2.5) 앞왼 (다리 윗부분 y=6이 엉덩이)
	float legSwing = sin((float)glfwGetTime() * 4.0f) * 18.0f;  //--- 회전각 줄임 (기존 30도)
	drawLegPart(shader, criperVao, base, 2, PART_VERTS, glm::vec3(2.5f, 6.0f, 2.5f), -legSwing);   // 뒤오른다리
	drawLegPart(shader, criperVao, base, 3, PART_VERTS, glm::vec3(-2.5f, 6.0f, 2.5f), legSwing);   // 뒤왼다리
	drawLegPart(shader, criperVao, base, 4, PART_VERTS, glm::vec3(2.5f, 6.0f, -2.5f), legSwing);   // 앞오른다리
	drawLegPart(shader, criperVao, base, 5, PART_VERTS, glm::vec3(-2.5f, 6.0f, -2.5f), -legSwing); // 앞왼다리
}

// 엔더맨
void draw_enderman_textured(Shader* shader, glm::vec3 worldPos, float facingDeg) {
	const int PART_VERTS = 36;

	glm::mat4 base = glm::translate(glm::mat4(1.0f), worldPos)
		* glm::rotate(glm::mat4(1.0f), glm::radians(facingDeg), glm::vec3(0.0f, 1.0f, 0.0f))
		* glm::scale(glm::mat4(1.0f), glm::vec3(0.13f));

	//--- 머리 + 몸통 (고정)
	glBindVertexArray(endermanVao);
	shader->setMat4("modelTransform", base);
	glDrawArrays(GL_TRIANGLES, 0, PART_VERTS * 2);

	//--- 팔다리: 좀비처럼 같은 쪽끼리 번갈아 움직이고, 팔은 같은 쪽 다리와 반대 방향으로 움직임
	//--- 팔 윗부분(어깨) y=42, 다리 윗부분(엉덩이) y=30
	float legSwing = sin((float)glfwGetTime() * 4.0f) * 18.0f;  //--- 회전각 줄임 (기존 30도)
	drawLegPart(shader, endermanVao, base, 2, PART_VERTS, glm::vec3(-5.0f, 42.0f, 0.0f), -legSwing);  // 오른팔 (오른다리랑 반대)
	drawLegPart(shader, endermanVao, base, 3, PART_VERTS, glm::vec3(5.0f, 42.0f, 0.0f), legSwing);    // 왼팔 (왼다리랑 반대)
	drawLegPart(shader, endermanVao, base, 4, PART_VERTS, glm::vec3(-2.0f, 30.0f, 0.0f), legSwing);   // 오른다리
	drawLegPart(shader, endermanVao, base, 5, PART_VERTS, glm::vec3(2.0f, 30.0f, 0.0f), -legSwing);   // 왼다리
}