#include "Shader.h"
#include "stb_image.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <GL/glew.h>
#include <gl/glm/glm.hpp>
#include <gl/glm/gtc/matrix_transform.hpp>

namespace {
	const int MAX_LINE_LENGTH = 1024;

	struct Vertex { float x, y, z; };
	struct Face { unsigned int v1, v2, v3; };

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
		size_t vertexCount = 0;

		while (fgets(line, sizeof(line), file)) {
			if (line[0] == 'v' && line[1] == ' ')
				vertexCount++;
		}
		fseek(file, 0, SEEK_SET);

		Vertex* vertices = (Vertex*)malloc(vertexCount * sizeof(Vertex));
		size_t vertexIndex = 0;
		std::vector<Face> faces;

		while (fgets(line, sizeof(line), file)) {
			read_newline(line);

			if (line[0] == 'v' && line[1] == ' ') {
				sscanf_s(line + 2, "%f %f %f", &vertices[vertexIndex].x,
					&vertices[vertexIndex].y, &vertices[vertexIndex].z);
				vertexIndex++;
			}
			else if (line[0] == 'f' && line[1] == ' ') {
				std::vector<unsigned int> idx;
				char* ctx = nullptr;
				char* tok = strtok_s(line + 2, " ", &ctx);
				while (tok != nullptr) {
					idx.push_back((unsigned int)atoi(tok) - 1);
					tok = strtok_s(nullptr, " ", &ctx);
				}
				for (size_t i = 1; i + 1 < idx.size(); i++) {
					Face f;
					f.v1 = idx[0]; f.v2 = idx[i]; f.v3 = idx[i + 1];
					faces.push_back(f);
				}
			}
		}
		fclose(file);

		Face* faceArray = (Face*)malloc(faces.size() * sizeof(Face));
		memcpy(faceArray, faces.data(), faces.size() * sizeof(Face));

		*outVertices = vertices;
		*outVertexCount = vertexCount;
		*outFaces = faceArray;
		*outFaceCount = faces.size();
	}

	struct Mesh { GLuint vao = 0; int vertexCount = 0; };

	Mesh load_obj_mesh(const char* filename) {
		Vertex* vertices; size_t objVertexCount;
		Face* faces; size_t faceCount;
		read_obj_file(filename, &vertices, &objVertexCount, &faces, &faceCount);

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
				size_t k = (i * 3 + j) * 6;
				data[k + 0] = p[j].x; data[k + 1] = p[j].y; data[k + 2] = p[j].z;
				data[k + 3] = normal.x; data[k + 4] = normal.y; data[k + 5] = normal.z;
			}
		}
		free(vertices);
		free(faces);

		Mesh mesh;
		mesh.vertexCount = (int)n;

		GLuint vbo;
		glGenVertexArrays(1, &mesh.vao);
		glBindVertexArray(mesh.vao);
		glGenBuffers(1, &vbo);
		glBindBuffer(GL_ARRAY_BUFFER, vbo);
		glBufferData(GL_ARRAY_BUFFER, n * 6 * sizeof(GLfloat), data, GL_STATIC_DRAW);
		glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(GLfloat), (void*)0);
		glEnableVertexAttribArray(0);
		glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(GLfloat), (void*)(3 * sizeof(GLfloat)));
		glEnableVertexAttribArray(1);

		free(data);
		return mesh;
	}

	struct Item {
		Mesh mesh;
		glm::vec3 position;
		glm::vec3 color;
		float scale;
	};

	std::vector<Item> items;
	Mesh headMesh;

	//====================== 텍스처 입힌 총(UV 있는 obj) ======================

	struct TexMesh { GLuint vao = 0; int vertexCount = 0; };

	//--- obj를 UV까지 살려서 읽는다 (법선은 큐브/아이템 로더와 같게 면마다 다시 계산)
	TexMesh load_textured_obj(const char* filename) {
		FILE* file;
		fopen_s(&file, filename, "r");
		if (!file) {
			perror("Error opening file");
			exit(EXIT_FAILURE);
		}

		char line[MAX_LINE_LENGTH];
		std::vector<glm::vec3> positions;
		std::vector<glm::vec2> uvs;

		struct Corner { int p, t; };
		std::vector<std::vector<Corner>> polys;  //--- 면(삼각형~다각형)마다 코너 리스트

		while (fgets(line, sizeof(line), file)) {
			read_newline(line);

			if (line[0] == 'v' && line[1] == ' ') {
				float x, y, z;
				sscanf_s(line + 2, "%f %f %f", &x, &y, &z);
				positions.push_back(glm::vec3(x, y, z));
			}
			else if (line[0] == 'v' && line[1] == 't' && line[2] == ' ') {
				float u, v;
				sscanf_s(line + 3, "%f %f", &u, &v);
				uvs.push_back(glm::vec2(u, v));
			}
			else if (line[0] == 'f' && line[1] == ' ') {
				std::vector<Corner> poly;
				char* ctx = nullptr;
				char* tok = strtok_s(line + 2, " ", &ctx);
				while (tok != nullptr) {
					int p = 0, t = 0, n = 0;
					if (sscanf_s(tok, "%d/%d/%d", &p, &t, &n) < 2)
						sscanf_s(tok, "%d", &p);  //--- "번호"만 있는 경우 (텍스처 없음)
					Corner c; c.p = p - 1; c.t = t - 1;
					poly.push_back(c);
					tok = strtok_s(nullptr, " ", &ctx);
				}
				polys.push_back(poly);
			}
		}
		fclose(file);

		std::vector<float> data;  //--- 위치3 + 법선3 + uv2
		for (const std::vector<Corner>& poly : polys) {
			for (size_t i = 1; i + 1 < poly.size(); i++) {
				Corner c[3] = { poly[0], poly[i], poly[i + 1] };
				glm::vec3 p[3] = { positions[c[0].p], positions[c[1].p], positions[c[2].p] };
				glm::vec3 normal = glm::normalize(glm::cross(p[1] - p[0], p[2] - p[0]));

				for (int j = 0; j < 3; j++) {
					glm::vec2 uv = (c[j].t >= 0 && c[j].t < (int)uvs.size()) ? uvs[c[j].t] : glm::vec2(0.0f);
					data.push_back(p[j].x); data.push_back(p[j].y); data.push_back(p[j].z);
					data.push_back(normal.x); data.push_back(normal.y); data.push_back(normal.z);
					data.push_back(uv.x); data.push_back(uv.y);
				}
			}
		}

		TexMesh mesh;
		mesh.vertexCount = (int)(data.size() / 8);

		GLuint vbo;
		glGenVertexArrays(1, &mesh.vao);
		glBindVertexArray(mesh.vao);
		glGenBuffers(1, &vbo);
		glBindBuffer(GL_ARRAY_BUFFER, vbo);
		glBufferData(GL_ARRAY_BUFFER, data.size() * sizeof(float), data.data(), GL_STATIC_DRAW);
		glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)0);
		glEnableVertexAttribArray(0);
		glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)(3 * sizeof(float)));
		glEnableVertexAttribArray(1);
		glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)(6 * sizeof(float)));
		glEnableVertexAttribArray(2);

		return mesh;
	}

	//--- obj 전부가 공유하는 텍스처 아틀라스(obj/Textures_Guns.png) 하나만 읽으면 됨
	GLuint load_texture(const char* filename) {
		int w, h, ch;
		stbi_set_flip_vertically_on_load(true);
		unsigned char* imgData = stbi_load(filename, &w, &h, &ch, 0);
		if (!imgData) {
			printf("텍스처 로드 실패: %s\n", filename);
			return 0;
		}
		GLenum format = (ch == 4) ? GL_RGBA : GL_RGB;

		GLuint tex;
		glGenTextures(1, &tex);
		glBindTexture(GL_TEXTURE_2D, tex);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		glTexImage2D(GL_TEXTURE_2D, 0, format, w, h, 0, format, GL_UNSIGNED_BYTE, imgData);
		stbi_image_free(imgData);
		return tex;
	}

	struct TexturedItem {
		TexMesh mesh;
		glm::vec3 position;
		float scale;
	};

	std::vector<TexturedItem> texturedItems;
	GLuint gunTexture = 0;
}

void init_item() {
	items.push_back({ load_obj_mesh("obj/key.obj"),       glm::vec3(0.0f, 1.0f, 160.0f),  glm::vec3(1.0f, 0.85f, 0.2f), 1.0f });
	items.push_back({ load_obj_mesh("obj/rainbow.obj"),   glm::vec3(10.0f, 1.0f, 150.0f), glm::vec3(1.0f, 1.0f, 1.0f),  1.0f });
	items.push_back({ load_obj_mesh("obj/lantern.obj"),   glm::vec3(-10.0f, 1.0f, 150.0f), glm::vec3(0.9f, 0.7f, 0.3f), 1.0f });
	items.push_back({ load_obj_mesh("obj/box.obj"),       glm::vec3(0.0f, 0.5f, 140.0f),   glm::vec3(0.6f, 0.4f, 0.2f), 1.0f });
	items.push_back({ load_obj_mesh("obj/box_cover.obj"), glm::vec3(0.0f, 0.5f, 140.0f),   glm::vec3(0.5f, 0.3f, 0.15f), 1.0f });

	headMesh = load_obj_mesh("obj/cube.obj");
}

void draw_item(Shader* shader) {
	for (const Item& item : items) {
		glm::mat4 model = glm::translate(glm::mat4(1.0f), item.position)
			* glm::scale(glm::mat4(1.0f), glm::vec3(item.scale));
		shader->setMat4("model", model);
		shader->setVec3("objectColor", item.color);
		glBindVertexArray(item.mesh.vao);
		glDrawArrays(GL_TRIANGLES, 0, item.mesh.vertexCount);
	}
}

const glm::vec3 PLAYER_HEAD_COLOR = glm::vec3(0.9f, 0.8f, 0.6f);
const glm::vec3 PLAYER_HEAD_TOP_COLOR = glm::vec3(1.0f, 0.0f, 0.0f);

void draw_player_head(Shader* shader, const glm::vec3& playerPos) {
	glm::mat4 model = glm::translate(glm::mat4(1.0f), playerPos)
		* glm::scale(glm::mat4(1.0f), glm::vec3(1.5f));
	shader->setMat4("model", model);
	shader->setVec3("objectColor", PLAYER_HEAD_COLOR);
	shader->setVec3("topColor", PLAYER_HEAD_TOP_COLOR);
	glBindVertexArray(headMesh.vao);
	glDrawArrays(GL_TRIANGLES, 0, headMesh.vertexCount);
}

void draw_textured_items(Shader* shader) {
	if (gunTexture == 0)
		return;

	shader->setBool("useTexture", true);
	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, gunTexture);
	shader->setInt("outTexture", 0);

	for (const TexturedItem& item : texturedItems) {
		glm::mat4 model = glm::translate(glm::mat4(1.0f), item.position)
			* glm::scale(glm::mat4(1.0f), glm::vec3(item.scale));
		shader->setMat4("model", model);
		glBindVertexArray(item.mesh.vao);
		glDrawArrays(GL_TRIANGLES, 0, item.mesh.vertexCount);
	}

	shader->setBool("useTexture", false);  //--- 다음에 그려질 것들(아이템/벽 등)은 다시 단색으로
}