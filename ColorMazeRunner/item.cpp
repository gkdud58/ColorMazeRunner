#include "Shader.h"
#include "stb_image.h"
#include "sound.h"
#include "c4.h"
#include "inventory.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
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
		float rotationY;  //--- 세워 놓을 방향 (도 단위, Y축 기준 고정값)
		bool isLid;       //--- true면 상자 뚜껑: 플레이어가 가까이 오면 열림
		float openAmount; //--- 0: 닫힘, 1: 완전히 열림 (부드럽게 열리는 애니메이션용, 처음엔 0)
	};

	const float LID_OPEN_DIST = 6.0f;     //--- 이 거리 안으로 오면 뚜껑이 열림
	const float LID_OPEN_ANGLE = -65.0f;  //--- 완전히 열렸을 때 X축 회전 각도(도)
	const float LID_OPEN_SPEED = 4.0f;    //--- 열리고 닫히는 속도

	std::vector<Item> items;
	std::vector<bool> lidOpen;  //--- 뚜껑마다 "지금 열려 있는지" (E로 토글, 처음엔 닫힘)
	Mesh headMesh;

	const float LID_SOUND_SPLIT = 1.5f;  //--- boxsound.mp3에서 여는 소리/닫는 소리 구간 경계(초)

	//====================== 상자 속 아이템 ======================
	//--- 미로 안 상자 6개에 아이템 12개를 나눠 넣음 (열쇠 2, 조명 1, C4 4, 무지개 물감 5)
	//--- - 열쇠: 문 두 개를 생각해서 위치 고정 (아래 KEY_BOXES)
	//--- - 나머지 10개: 게임마다 섞어서, 열쇠 없는 상자부터 한 개씩 돌아가며 넣음
	//---   -> 열쇠 없는 상자 4개는 2개씩, 열쇠 상자 2개는 열쇠 + 1개 = 모든 상자가 2개씩
	//--- 새 아이템을 넣으려면: inventory.h의 ItemType에 추가 -> LOOT_POOL에 개수 -> pickupSound / drawLootItem에 한 줄씩

	//--- 열쇠 상자: 입구(아래 가운데)에서 왼쪽, 오른쪽으로 갈라져서 맵을 넓게 돌아다녀야 둘 다 모임
	//---   (-85, 45): 왼쪽 아래 "아이템" 상자 (입구에서 보라색 길)
	//---   ( 85,-45): 오른쪽 위 상자 (하늘색 길 끝, 위쪽 문 가는 길)
	const glm::vec2 KEY_BOXES[] = { glm::vec2(-85.0f, 45.0f), glm::vec2(85.0f, -45.0f) };

	struct LootCount { ItemType type; int count; };
	const LootCount LOOT_POOL[] = {
		{ ITEM_LANTERN, 1 },
		{ ITEM_C4,      4 },
		{ ITEM_RAINBOW, 5 },
	};

	const float MAZE_HALF = 100.0f;   //--- 이 안쪽 상자만 아이템을 넣음 (미로 밖 테스트 상자는 빈 상자)
	const float LOOT_HEIGHT = 0.2f;   //--- 상자 바닥에서 아이템을 띄우는 높이
	const float LOOT_SPACING = 1.6f;  //--- 상자 안에 여러 개 있을 때 옆으로 벌리는 간격

	std::vector<std::vector<ItemType>> boxLoot;  //--- items와 같은 인덱스. 뚜껑(isLid)인 칸에만 의미 있음
	float lootTime = 0.0f;                       //--- 무지개 물감 색 바꾸기용

	bool isMazeBox(const Item& it) {
		return it.isLid && fabsf(it.position.x) < MAZE_HALF && fabsf(it.position.z) < MAZE_HALF;
	}

	bool isKeyBox(const Item& it) {
		for (const glm::vec2& k : KEY_BOXES)
			if (fabsf(it.position.x - k.x) < 1.0f && fabsf(it.position.z - k.y) < 1.0f)
				return true;
		return false;
	}

	template <typename T> void shuffle(std::vector<T>& v) {
		for (int i = (int)v.size() - 1; i > 0; i--) {
			int j = rand() % (i + 1);
			T t = v[i]; v[i] = v[j]; v[j] = t;
		}
	}

	//--- 상자 개수가 바뀌면(처음 한 번, 또는 상자를 더 배치했을 때) 아이템을 새로 나눔
	void ensureLoot() {
		if (boxLoot.size() == items.size())
			return;
		boxLoot.assign(items.size(), std::vector<ItemType>());

		std::vector<int> normalBoxes, keyBoxes;
		for (size_t i = 0; i < items.size(); i++) {
			if (!isMazeBox(items[i]))
				continue;
			if (isKeyBox(items[i])) {
				boxLoot[i].push_back(ITEM_KEY);
				keyBoxes.push_back((int)i);
			}
			else
				normalBoxes.push_back((int)i);
		}

		std::vector<ItemType> pool;
		for (const LootCount& c : LOOT_POOL)
			for (int k = 0; k < c.count; k++)
				pool.push_back(c.type);
		shuffle(pool);
		shuffle(normalBoxes);
		shuffle(keyBoxes);

		//--- 열쇠 없는 상자 먼저, 그다음 열쇠 상자 순서로 한 개씩 돌아가며
		std::vector<int> order = normalBoxes;
		order.insert(order.end(), keyBoxes.begin(), keyBoxes.end());
		if (order.empty())
			return;
		for (size_t k = 0; k < pool.size(); k++)
			boxLoot[order[k % order.size()]].push_back(pool[k]);
	}

	void drawMesh(Shader* shader, const Mesh& m, const glm::mat4& model, const glm::vec3& color) {
		shader->setMat4("model", model);
		shader->setVec3("objectColor", color);
		shader->setVec3("topColor", color);
		glBindVertexArray(m.vao);
		glDrawArrays(GL_TRIANGLES, 0, m.vertexCount);
	}

	glm::vec3 hue(float h) {
		h = h - floorf(h);
		return glm::clamp(glm::vec3(fabsf(h * 6 - 3) - 1, 2 - fabsf(h * 6 - 2), 2 - fabsf(h * 6 - 4)), 0.0f, 1.0f);
	}

	//--- 상자 안 아이템 하나 그리기 (model: 상자 바닥 가운데, 상자 방향 기준). 모델마다 크기를 상자에 맞춤
	void drawLootItem(Shader* shader, ItemType type, const glm::mat4& model) {
		static Mesh keyMesh, lanternMesh, rainbowMesh;
		if (keyMesh.vao == 0) {
			keyMesh = load_obj_mesh("obj/key.obj");
			lanternMesh = load_obj_mesh("obj/lantern.obj");
			rainbowMesh = load_obj_mesh("obj/rainbow.obj");
		}
		auto S = [](float s) { return glm::scale(glm::mat4(1.0f), glm::vec3(s)); };
		auto T = [](float x, float y, float z) { return glm::translate(glm::mat4(1.0f), glm::vec3(x, y, z)); };

		switch (type) {
		case ITEM_C4:
			c4_draw_model(shader, model);
			break;
		case ITEM_KEY:      //--- 길이 4.1 -> 약 1.6, 납작하게 눕힘
			drawMesh(shader, keyMesh, model * T(0.0f, 0.18f * 0.4f, -0.92f * 0.4f) * S(0.4f), glm::vec3(1.0f, 0.85f, 0.2f));
			break;
		case ITEM_LANTERN:  //--- 높이 3.5 -> 약 1.6
			drawMesh(shader, lanternMesh, model * T(0.0f, 1.03f * 0.45f, 0.0f) * S(0.45f), glm::vec3(0.9f, 0.7f, 0.3f));
			break;
		case ITEM_RAINBOW:  //--- 높이 8.8 -> 약 1.6, 색이 무지개로 바뀜
			drawMesh(shader, rainbowMesh, model * T(0.0f, 0.06f * 0.18f, 0.0f) * S(0.18f), hue(lootTime * 0.3f));
			break;
		default:
			break;
		}
	}

	const char* pickupSound(ItemType type) {
		if (type == ITEM_KEY) return "Resources/key_pickup.wav";
		return "Resources/pickup.wav";
	}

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

//--- 인벤토리 칸에 아이템을 2D 아이콘 대신 실제 3D 모델로 그릴 때 씀 (model: 회전만 적용, 크기/위치는 drawLootItem 기준 그대로)
void draw_item_icon(Shader* shader, ItemType type, const glm::mat4& model) {
	drawLootItem(shader, type, model);
}

//--- 시작 좌표(0, _, 115) 기준 z+30 지점에 세워두는 3D "Color Maze" 타이틀 사인 (obj/color_maze_title.obj)
//--- 높이(y=5)/크기는 obj 만들고 나서 실제로 보고 조정할 첫 추정값
void draw_title_sign(Shader* shader) {
	static Mesh titleSignMesh;
	static bool triedLoad = false;
	if (!triedLoad) {
		triedLoad = true;
		FILE* f;
		fopen_s(&f, "obj/color_maze_title.obj", "r");
		if (f) {
			fclose(f);
			titleSignMesh = load_obj_mesh("obj/color_maze_title.obj");
		}
	}
	if (titleSignMesh.vao == 0)
		return;  //--- obj 파일이 아직 없으면 그냥 안 그림 (게임이 꺼지지 않게)

	//--- obj가 가로 55, 세로 7 유닛짜리 블록 글자라 0.5배로 줄여서 세움 (첫 추정값, 보고 조정)
	glm::mat4 model = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 4.0f, 145.0f))
		* glm::scale(glm::mat4(1.0f), glm::vec3(0.5f));
	drawMesh(shader, titleSignMesh, model, glm::vec3(1.0f, 0.85f, 0.2f));
}

//--- 타이틀 사인 아래에 작게 세워두는 "PRESS ANY KEY" (obj/press_any_key.obj)
void draw_press_prompt(Shader* shader) {
	static Mesh pressMesh;
	static bool triedLoad = false;
	if (!triedLoad) {
		triedLoad = true;
		FILE* f;
		fopen_s(&f, "obj/press_any_key.obj", "r");
		if (f) {
			fclose(f);
			pressMesh = load_obj_mesh("obj/press_any_key.obj");
		}
	}
	if (pressMesh.vao == 0)
		return;  //--- obj 파일이 아직 없으면 그냥 안 그림 (게임이 꺼지지 않게)

	//--- obj가 가로 73, 세로 7 유닛짜리라 0.2배로 줄여서 사인 밑에 세움 (첫 추정값, 보고 조정)
	glm::mat4 model = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 1.0f, 145.0f))
		* glm::scale(glm::mat4(1.0f), glm::vec3(0.2f));
	drawMesh(shader, pressMesh, model, glm::vec3(1.0f, 0.85f, 0.2f));
}

void init_item() {
	items.push_back({ load_obj_mesh("obj/box.obj"),       glm::vec3(-85.0f, 0.0f, 45.0f),   glm::vec3(0.6f, 0.4f, 0.2f), 1.0f, -90.0f, false, 0.0f });
	items.push_back({ load_obj_mesh("obj/box_cover.obj"), glm::vec3(-85.0f, 0.0f, 45.0f),   glm::vec3(0.5f, 0.3f, 0.15f), 1.0f, -90.0f, true, 0.0f });

	items.push_back({ load_obj_mesh("obj/box.obj"),       glm::vec3(-5.0f, 0.0f, 55.0f),   glm::vec3(0.6f, 0.4f, 0.2f), 1.0f, 180.0f, false, 0.0f });
	items.push_back({ load_obj_mesh("obj/box_cover.obj"), glm::vec3(-5.0f, 0.0f, 55.0f),   glm::vec3(0.5f, 0.3f, 0.15f), 1.0f, 180.0f, true, 0.0f });

	items.push_back({ load_obj_mesh("obj/box.obj"),       glm::vec3(-55.0f, 0.0f, -65.0f),   glm::vec3(0.6f, 0.4f, 0.2f), 1.0f, 0.0f, false, 0.0f });
	items.push_back({ load_obj_mesh("obj/box_cover.obj"), glm::vec3(-55.0f, 0.0f, -65.0f),   glm::vec3(0.5f, 0.3f, 0.15f), 1.0f, 0.0f, true, 0.0f });

	items.push_back({ load_obj_mesh("obj/box.obj"),       glm::vec3(85.0f, 0.0f, -45.0f),   glm::vec3(0.6f, 0.4f, 0.2f), 1.0f, -90.0f, false, 0.0f });
	items.push_back({ load_obj_mesh("obj/box_cover.obj"), glm::vec3(85.0f, 0.0f, -45.0f),   glm::vec3(0.5f, 0.3f, 0.15f), 1.0f, -90.0f, true, 0.0f });

	items.push_back({ load_obj_mesh("obj/box.obj"),       glm::vec3(25.0f, 0.0f, 25.0f),   glm::vec3(0.6f, 0.4f, 0.2f), 1.0f, 180.0f, false, 0.0f });
	items.push_back({ load_obj_mesh("obj/box_cover.obj"), glm::vec3(25.0f, 0.0f, 25.0f),   glm::vec3(0.5f, 0.3f, 0.15f), 1.0f, 180.0f, true, 0.0f });

	items.push_back({ load_obj_mesh("obj/box.obj"),       glm::vec3(-45.0f, 0.0f, -5.0f),   glm::vec3(0.6f, 0.4f, 0.2f), 1.0f, 0.0f, false, 0.0f });
	items.push_back({ load_obj_mesh("obj/box_cover.obj"), glm::vec3(-45.0f, 0.0f, -5.0f),   glm::vec3(0.5f, 0.3f, 0.15f), 1.0f, 0.0f, true, 0.0f });


	headMesh = load_obj_mesh("obj/cube.obj");
}

void update_item(float dt) {
	if (lidOpen.size() != items.size())
		lidOpen.assign(items.size(), false);
	ensureLoot();
	lootTime += dt;

	for (size_t i = 0; i < items.size(); i++) {
		Item& item = items[i];
		if (!item.isLid)
			continue;

		float target = 0.0f;
		if (lidOpen[i])
			target = 1.0f;
		item.openAmount += (target - item.openAmount) * fmin(LID_OPEN_SPEED * dt, 1.0f);
	}
}

void item_interact(const glm::vec3& playerPos) {
	if (lidOpen.size() != items.size())
		lidOpen.assign(items.size(), false);

	for (size_t i = 0; i < items.size(); i++) {
		Item& item = items[i];
		if (!item.isLid)
			continue;
		if (glm::length(playerPos - item.position) >= LID_OPEN_DIST)
			continue;

		//--- 열려 있는 상자에 아이템이 있으면: 뚜껑은 그대로 두고 E 한 번에 하나씩 줍기 (왼쪽 것부터)
		//--- 아이템 창이 꽉 차서 못 넣으면 상자에 그대로 남음
		ensureLoot();
		if (lidOpen[i] && item.openAmount > 0.5f && !boxLoot[i].empty()) {
			ItemType t = boxLoot[i].front();
			if (inventory_add(t)) {
				boxLoot[i].erase(boxLoot[i].begin());
				sound_play(pickupSound(t), 0.7f);
			}
			return;
		}

		//--- 가장 먼저 찾은, 가까운 뚜껑 하나만 토글
		lidOpen[i] = !lidOpen[i];

		//--- boxsound.mp3 앞부분(0~1.5초)은 여는 소리, 뒷부분(1.5초~끝)은 닫는 소리
		if (lidOpen[i])
			sound_play_range("Resources/boxsound.mp3", 0.0f, LID_SOUND_SPLIT, 0.6f);
		else
			sound_play_range("Resources/boxsound.mp3", LID_SOUND_SPLIT, 10.0f, 0.6f);
		return;
	}
}

void draw_item(Shader* shader) {
	for (const Item& item : items) {
		//--- Y축 방향(rotationY)으로 세운 다음, 그 기준으로 뚜껑을 X축으로 들어올림
		glm::mat4 model = glm::translate(glm::mat4(1.0f), item.position)
			* glm::rotate(glm::mat4(1.0f), glm::radians(item.rotationY), glm::vec3(0.0f, 1.0f, 0.0f))
			* glm::rotate(glm::mat4(1.0f), glm::radians(item.openAmount * LID_OPEN_ANGLE), glm::vec3(1.0f, 0.0f, 0.0f))
			* glm::scale(glm::mat4(1.0f), glm::vec3(item.scale));
		shader->setMat4("model", model);
		shader->setVec3("objectColor", item.color);
		//--- topColor는 다른 곳(벽/머리)이 그리고 남긴 값이 그대로 남아있어서, 윗면도 원래 색 그대로 나오게 맞춰줌
		shader->setVec3("topColor", item.color);
		glBindVertexArray(item.mesh.vao);
		glDrawArrays(GL_TRIANGLES, 0, item.mesh.vertexCount);
	}

	//--- 뚜껑이 열리기 시작한 상자 안의 아이템 (상자와 같은 방향으로)
	for (size_t i = 0; i < items.size() && i < boxLoot.size(); i++) {
		const Item& lid = items[i];
		if (!lid.isLid || boxLoot[i].empty() || lid.openAmount < 0.02f)
			continue;
		glm::mat4 model = glm::translate(glm::mat4(1.0f), lid.position + glm::vec3(0.0f, LOOT_HEIGHT, 0.0f))
			* glm::rotate(glm::mat4(1.0f), glm::radians(lid.rotationY), glm::vec3(0.0f, 1.0f, 0.0f));
		//--- 여러 개면 상자 긴 쪽(x)으로 나란히
		int n = (int)boxLoot[i].size();
		for (int k = 0; k < n; k++) {
			float x = (k - (n - 1) * 0.5f) * LOOT_SPACING;
			drawLootItem(shader, boxLoot[i][k], model * glm::translate(glm::mat4(1.0f), glm::vec3(x, 0.0f, 0.0f)));
		}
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

const glm::vec3 MONSTER_HEAD_COLOR = glm::vec3(0.2f, 0.6f, 0.2f);
const glm::vec3 MONSTER_HEAD_TOP_COLOR = glm::vec3(1.0f, 1.0f, 0.0f);

//--- 미니맵에 몬스터 위치를 플레이어 머리와 같은 방식(윗면만 다른 색)으로 표시
void draw_monster_head(Shader* shader, const glm::vec3& monsterPos) {
	glm::mat4 model = glm::translate(glm::mat4(1.0f), monsterPos)
		* glm::scale(glm::mat4(1.0f), glm::vec3(1.5f));
	shader->setMat4("model", model);
	shader->setVec3("objectColor", MONSTER_HEAD_COLOR);
	shader->setVec3("topColor", MONSTER_HEAD_TOP_COLOR);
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