#include "Shader.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>

#include <GL/glew.h>
#include <gl/glm/glm.hpp>
#include <gl/glm/gtc/matrix_transform.hpp>

namespace {
	const int MAX_LINE_LENGTH = 234;

	struct Vertex { 
		float x, y, z; 
	};
	struct Face { 
		unsigned int v1, v2, v3; 
	};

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
void dfs();
void apply_manual_walls();
void init_maze() {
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

	dfs();
	apply_manual_walls();
}






const glm::vec3 FLOOR_COLOR = glm::vec3(0.85f, 0.85f, 0.85f);
const float FLOOR_SIZE = 350.0f;
const float FLOOR_THICKNESS = 0.4f;

const float MAZE_SIZE = 200.0f;

const glm::vec3 WALL_COLOR = glm::vec3(0.85f, 0.85f, 0.85f);
const glm::vec3 WALL_TOP_COLOR = glm::vec3(0,0,0);

const float WALL_THICK = 1.0f;
const float WAY_WIDE = 10.0f;

const float wall4_width = (MAZE_SIZE / 2) - (WAY_WIDE / 2);
const float wall4_center = ((WAY_WIDE / 2) + (MAZE_SIZE / 2)) / 2.0f;

// dfs알고리즘
const int GRID_N = (int)(MAZE_SIZE / WAY_WIDE);

enum Dir {
	North = 0,
	South = 1,
	East = 2,
	West = 3
};

struct Cell {
	bool visited = false;
	bool wall[4] = { true, true, true, true };
};

Cell grid[GRID_N][GRID_N]; // [row][col]

const int dir_row[4] = { -1, 1, 0, 0 };
const int dir_col[4] = { 0, 0, 1, -1 };

int opposite(int dir) {
	const int opp[4] = { South, North, West, East };
	return opp[dir];
}

void dfs() {
	srand(1795977512);


	for (int r = 0; r < GRID_N; r++)
		for (int c = 0; c < GRID_N; c++)
			grid[r][c] = Cell();

	struct Pos { 
		int row, col; 
	};


	Pos stack[GRID_N * GRID_N];
	int stackTop = 0;

	int startRow = GRID_N - 1;
	int startCol = GRID_N / 2; // 입구(앞벽) 쪽에서 시작

	grid[startRow][startCol].visited = true;
	stack[stackTop++] = { startRow, startCol };

	while (stackTop > 0) {
		Pos cur = stack[stackTop - 1];

		int candidates[4];
		int candidateCount = 0;


		for (int dir = 0; dir < 4; dir++) {
			int nr = cur.row + dir_row[dir];
			int nc = cur.col + dir_col[dir];


			if (nr < 0 || nr >= GRID_N || nc < 0 || nc >= GRID_N) 
				continue;

			if (grid[nr][nc].visited) 
				continue;


			candidates[candidateCount++] = dir;
		}

		if (candidateCount == 0) {
			stackTop--;
			continue;
		}

		int dir = candidates[rand() % candidateCount];
		int nr = cur.row + dir_row[dir];
		int nc = cur.col + dir_col[dir];

		grid[cur.row][cur.col].wall[dir] = false;
		grid[nr][nc].wall[opposite(dir)] = false;
		grid[nr][nc].visited = true;
		stack[stackTop++] = { nr, nc };
	}
}

float cell_center_x(int col) {
	return -MAZE_SIZE / 2.0f + WAY_WIDE / 2.0f + col * WAY_WIDE;
}

float cell_center_z(int row) {
	return -MAZE_SIZE / 2.0f + WAY_WIDE / 2.0f + row * WAY_WIDE;
}

void set_wall(int row, int col, int dir, bool open) {
	if (row < 0 || row >= GRID_N || col < 0 || col >= GRID_N) 
		return;
	grid[row][col].wall[dir] = !open;
}



// 벽 수정하는 곳 true가 벽 지우는, false가 벽 채우는
void apply_manual_walls() {
	set_wall(19, 9, East, true);
	set_wall(18, 9, East, true);
	set_wall(19, 10, South, true);
	set_wall(10, 3, South, true);
	set_wall(10, 19, South, true);
	set_wall(1, 6, South, true);
	set_wall(5, 17, South, false);
	set_wall(10, 10, South, false);
	set_wall(14, 1, East, false);
}




// ========================= 미로 그리는 용도 / 벽 추가 여기서 =========================

void draw_maze(Shader* shader) {
	glBindVertexArray(vao);

	glm::mat4 floor = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, -FLOOR_THICKNESS * 0.5f, 0.0f))
		* glm::scale(glm::mat4(1.0f), glm::vec3(FLOOR_SIZE, FLOOR_THICKNESS, FLOOR_SIZE));
	shader->setMat4("model", floor);
	shader->setVec3("objectColor", FLOOR_COLOR);
	shader->setVec3("topColor", FLOOR_COLOR);
	glDrawArrays(GL_TRIANGLES, 0, vertexCount);

	// 오른쪽 벽
	glm::mat4 wall1 = glm::translate(glm::mat4(1.0f), glm::vec3(MAZE_SIZE/2, 0.0f, 0.0f))
		* glm::scale(glm::mat4(1.0f), glm::vec3(WALL_THICK, 20.0f, MAZE_SIZE));
	shader->setMat4("model", wall1);
	shader->setVec3("objectColor", WALL_COLOR);
	shader->setVec3("topColor", WALL_TOP_COLOR);
	glDrawArrays(GL_TRIANGLES, 0, vertexCount);

	// 왼쪽벽
	glm::mat4 wall2 = glm::translate(glm::mat4(1.0f), glm::vec3(-MAZE_SIZE/2, 0.0f, 0.0f))
		* glm::scale(glm::mat4(1.0f), glm::vec3(WALL_THICK, 20.0f, MAZE_SIZE));
	shader->setMat4("model", wall2);
	shader->setVec3("objectColor", WALL_COLOR);
	shader->setVec3("topColor", WALL_TOP_COLOR);
	glDrawArrays(GL_TRIANGLES, 0, vertexCount);

	// 출구(왼뒷벽)
	glm::mat4 wall3_1 = glm::translate(glm::mat4(1.0f), glm::vec3(-30, 0.0f, -(MAZE_SIZE/2)))
		* glm::scale(glm::mat4(1.0f), glm::vec3(140, 20.0f, WALL_THICK));
	shader->setMat4("model", wall3_1);
	shader->setVec3("objectColor", WALL_COLOR);
	shader->setVec3("topColor", WALL_TOP_COLOR);
	glDrawArrays(GL_TRIANGLES, 0, vertexCount);
	// 출구(오뒷벽)
	glm::mat4 wall3_2 = glm::translate(glm::mat4(1.0f), glm::vec3(75, 0.0f, -(MAZE_SIZE / 2)))
		* glm::scale(glm::mat4(1.0f), glm::vec3(50, 20.0f, WALL_THICK));
	shader->setMat4("model", wall3_2);
	shader->setVec3("objectColor", WALL_COLOR);
	shader->setVec3("topColor", WALL_TOP_COLOR);
	glDrawArrays(GL_TRIANGLES, 0, vertexCount);

	// 입구(왼앞벽)
	glm::mat4 wall4_1 = glm::translate(glm::mat4(1.0f), glm::vec3(-50, 0.0f, MAZE_SIZE/2))
		* glm::scale(glm::mat4(1.0f), glm::vec3(100, 20.0f, WALL_THICK));
	shader->setMat4("model", wall4_1);
	shader->setVec3("objectColor", WALL_COLOR);
	shader->setVec3("topColor", WALL_TOP_COLOR);
	glDrawArrays(GL_TRIANGLES, 0, vertexCount);

	// 입구(오앞벽)
	glm::mat4 wall4_2 = glm::translate(glm::mat4(1.0f), glm::vec3(55, 0.0f, MAZE_SIZE/2))
		* glm::scale(glm::mat4(1.0f), glm::vec3(90, 20.0f, WALL_THICK));
	shader->setMat4("model", wall4_2);
	shader->setVec3("objectColor", WALL_COLOR);
	shader->setVec3("topColor", WALL_TOP_COLOR);
	glDrawArrays(GL_TRIANGLES, 0, vertexCount);

	// 미로 내부 벽
	for (int row = 0; row < GRID_N; row++) {
		for (int col = 0; col < GRID_N; col++) {
			float cx = cell_center_x(col);
			float cz = cell_center_z(row);

			if (grid[row][col].wall[East]) {
				glm::mat4 wallE = glm::translate(glm::mat4(1.0f), glm::vec3(cx + WAY_WIDE / 2.0f, 0.0f, cz))
					* glm::scale(glm::mat4(1.0f), glm::vec3(WALL_THICK, 20.0f, WAY_WIDE));
				shader->setMat4("model", wallE);
				shader->setVec3("objectColor", WALL_COLOR);
				shader->setVec3("topColor", WALL_TOP_COLOR);
				glDrawArrays(GL_TRIANGLES, 0, vertexCount);
			}

			if (grid[row][col].wall[South]) {
				glm::mat4 wallS = glm::translate(glm::mat4(1.0f), glm::vec3(cx, 0.0f, cz + WAY_WIDE / 2.0f))
					* glm::scale(glm::mat4(1.0f), glm::vec3(WAY_WIDE, 20.0f, WALL_THICK));
				shader->setMat4("model", wallS);
				shader->setVec3("objectColor", WALL_COLOR);
				shader->setVec3("topColor", WALL_TOP_COLOR);
				glDrawArrays(GL_TRIANGLES, 0, vertexCount);
			}
		}
	}
}

