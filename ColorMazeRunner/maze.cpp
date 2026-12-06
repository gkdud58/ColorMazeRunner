#include "Shader.h"
#include "door.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <vector>
#include <queue>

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
void build_walls();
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
	build_walls();  // 미로가 정해진 뒤 벽 목록(그리기+충돌용) 만들기
}






const glm::vec3 FLOOR_COLOR = glm::vec3(0.59f, 0.82f, 0.59f);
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




// ========================= 벽 목록 / 벽 추가 여기서 =========================
// 벽은 전부 상자 하나(가운데 위치 + 크기)로 표현한다.
// 그리기(draw_maze)와 충돌 검사(maze_is_blocked)가 이 목록 하나를 같이 쓰므로
// 여기서 벽을 추가/수정하면 화면과 충돌이 항상 똑같이 맞는다.

struct WallBox {
	glm::vec3 center;
	glm::vec3 size;
	bool breakable = true;  //--- C4로 부술 수 있는지 (바깥 벽은 false)
};

std::vector<WallBox> walls;

const float WALL_HEIGHT = 20.0f;

void add_wall(float x, float z, float sizeX, float sizeZ) {
	walls.push_back({ glm::vec3(x, 0.0f, z), glm::vec3(sizeX, WALL_HEIGHT, sizeZ) });
}

void build_walls() {
	walls.clear();

	// 오른쪽 벽
	add_wall(MAZE_SIZE / 2, 0.0f, WALL_THICK, MAZE_SIZE);
	// 왼쪽벽
	add_wall(-MAZE_SIZE / 2, 0.0f, WALL_THICK, MAZE_SIZE);
	// 출구(왼뒷벽)
	add_wall(-30, -(MAZE_SIZE / 2), 140, WALL_THICK);
	// 출구(오뒷벽)
	add_wall(75, -(MAZE_SIZE / 2), 50, WALL_THICK);
	// 입구(왼앞벽)
	add_wall(-50, MAZE_SIZE / 2, 100, WALL_THICK);
	// 입구(오앞벽)
	add_wall(55, MAZE_SIZE / 2, 90, WALL_THICK);

	// 바깥 벽은 C4로 안 부서짐 (맵 밖으로 못 나가게)
	for (WallBox& w : walls)
		w.breakable = false;

	// 미로 내부 벽 (각 칸의 동쪽/남쪽 벽만 만든다. 북쪽/서쪽은 옆 칸의 동쪽/남쪽 벽이거나 바깥 벽)
	for (int row = 0; row < GRID_N; row++) {
		for (int col = 0; col < GRID_N; col++) {
			float cx = cell_center_x(col);
			float cz = cell_center_z(row);

			if (grid[row][col].wall[East])
				add_wall(cx + WAY_WIDE / 2.0f, cz, WALL_THICK, WAY_WIDE);

			if (grid[row][col].wall[South])
				add_wall(cx, cz + WAY_WIDE / 2.0f, WAY_WIDE, WALL_THICK);
		}
	}
}


// ========================= 충돌 검사 =========================
// 플레이어를 위에서 본 원(반지름 PLAYER_RADIUS)으로 보고, 벽 상자와 겹치는지 xz 평면에서 검사한다.

const float PLAYER_RADIUS = 0.5f;  // 클수록 벽에서 멀리 멈춤

bool maze_is_blocked(const glm::vec3& pos) {
	for (const WallBox& w : walls) {
		float halfX = w.size.x * 0.5f;
		float halfZ = w.size.z * 0.5f;

		// 상자 안에서 플레이어와 가장 가까운 점
		float nearX = glm::clamp(pos.x, w.center.x - halfX, w.center.x + halfX);
		float nearZ = glm::clamp(pos.z, w.center.z - halfZ, w.center.z + halfZ);

		float dx = pos.x - nearX;
		float dz = pos.z - nearZ;
		if (dx * dx + dz * dz < PLAYER_RADIUS * PLAYER_RADIUS)
			return true;
	}
	return door_blocked_xz(pos, PLAYER_RADIUS);  //--- 닫힌 문도 벽처럼
}

// ========================= 길찾기 (BFS) =========================
// 몬스터가 미로 벽을 알고 플레이어를 쫓아오게 하는 데 씀: 월드 좌표 -> 미로 칸(row,col) 변환 뒤,
// 칸 그래프(grid[].wall)에서 BFS로 최단 경로를 구해 바로 다음에 가야 할 칸의 중심 좌표를 돌려준다.

int world_to_col(const glm::vec3& pos) {
	int col = (int)roundf((pos.x + MAZE_SIZE / 2.0f - WAY_WIDE / 2.0f) / WAY_WIDE);
	return glm::clamp(col, 0, GRID_N - 1);
}

int world_to_row(const glm::vec3& pos) {
	int row = (int)roundf((pos.z + MAZE_SIZE / 2.0f - WAY_WIDE / 2.0f) / WAY_WIDE);
	return glm::clamp(row, 0, GRID_N - 1);
}

//--- from이 속한 칸에서 to가 속한 칸까지 가는 길의 첫 걸음(다음 칸의 중심)을 outNext에 담아 돌려준다.
//--- 이미 같은 칸이면 to를 그대로 돌려줌. 경로가 없으면(이 미로에서는 생길 수 없음) false.
bool maze_next_step(const glm::vec3& from, const glm::vec3& to, glm::vec3& outNext) {
	int startRow = world_to_row(from), startCol = world_to_col(from);
	int goalRow = world_to_row(to), goalCol = world_to_col(to);

	if (startRow == goalRow && startCol == goalCol) {
		outNext = to;
		return true;
	}

	static bool visited[GRID_N][GRID_N];
	static int parentRow[GRID_N][GRID_N];
	static int parentCol[GRID_N][GRID_N];
	for (int r = 0; r < GRID_N; r++)
		for (int c = 0; c < GRID_N; c++)
			visited[r][c] = false;

	struct Pos { int row, col; };
	std::queue<Pos> q;
	q.push({ startRow, startCol });
	visited[startRow][startCol] = true;

	bool found = false;
	while (!q.empty()) {
		Pos cur = q.front();
		q.pop();
		if (cur.row == goalRow && cur.col == goalCol) {
			found = true;
			break;
		}
		for (int dir = 0; dir < 4; dir++) {
			if (grid[cur.row][cur.col].wall[dir])
				continue;  //--- 벽이 있으면 그 방향으로는 못 지나감
			int nr = cur.row + dir_row[dir];
			int nc = cur.col + dir_col[dir];
			if (nr < 0 || nr >= GRID_N || nc < 0 || nc >= GRID_N || visited[nr][nc])
				continue;
			visited[nr][nc] = true;
			parentRow[nr][nc] = cur.row;
			parentCol[nr][nc] = cur.col;
			q.push({ nr, nc });
		}
	}

	if (!found)
		return false;

	//--- goal에서 역추적해서 start 바로 다음 칸을 찾음
	int row = goalRow, col = goalCol;
	int prevRow = goalRow, prevCol = goalCol;
	while (!(row == startRow && col == startCol)) {
		prevRow = row;
		prevCol = col;
		int pr = parentRow[row][col];
		int pc = parentCol[row][col];
		row = pr;
		col = pc;
	}

	outNext = glm::vec3(cell_center_x(prevCol), from.y, cell_center_z(prevRow));
	return true;
}

//--- 작은 공(총알 등)이 벽에 닿았는지: 3D로 검사 (벽 높이도 봄)
bool maze_blocked_at(const glm::vec3& pos, float radius) {
	for (const WallBox& w : walls) {
		glm::vec3 half = w.size * 0.5f;
		glm::vec3 nearest = glm::clamp(pos, w.center - half, w.center + half);
		glm::vec3 d = pos - nearest;
		if (glm::dot(d, d) < radius * radius)
			return true;
	}
	glm::vec3 hp, hn;
	return door_hit_point(pos, radius, hp, hn);  //--- 닫힌 문도 벽처럼
}

//--- 총알이 벽에 닿은 정확한 위치(hitPoint)와 벽이 바라보는 방향(hitNormal)을 구한다. 데칼 찍을 때 씀.
bool maze_wall_hit_point(const glm::vec3& pos, float radius, glm::vec3& outPoint, glm::vec3& outNormal) {
	for (const WallBox& w : walls) {
		glm::vec3 half = w.size * 0.5f;
		glm::vec3 nearest = glm::clamp(pos, w.center - half, w.center + half);
		glm::vec3 d = pos - nearest;
		float distSq = glm::dot(d, d);
		if (distSq < radius * radius) {
			outPoint = nearest;
			float dist = sqrt(distSq);
			if (dist > 0.0001f)
				outNormal = d / dist;
			else
				outNormal = glm::vec3(0.0f, 0.0f, 1.0f);
			return true;
		}
	}
	return door_hit_point(pos, radius, outPoint, outNormal);  //--- 닫힌 문에도 물감이 묻음
}


//--- C4 폭발: center에서 radius 안에 닿는 안쪽 벽을 없앤다. 부서진 벽의 가운데/크기를 돌려줌 (파편 연출용)
std::vector<glm::vec3> maze_break_walls(const glm::vec3& center, float radius, std::vector<glm::vec3>* outSizes) {
	std::vector<glm::vec3> broken;
	for (size_t i = 0; i < walls.size();) {
		const WallBox& w = walls[i];
		glm::vec3 half = w.size * 0.5f;
		glm::vec3 nearest = glm::clamp(center, w.center - half, w.center + half);
		glm::vec3 d = center - nearest;
		if (w.breakable && glm::dot(d, d) < radius * radius) {
			broken.push_back(w.center);
			if (outSizes) outSizes->push_back(w.size);
			walls.erase(walls.begin() + i);
			continue;
		}
		i++;
	}
	return broken;
}


// ========================= 미로 그리는 용도 =========================

void draw_maze(Shader* shader) {
	glBindVertexArray(vao);

	glm::mat4 floor = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, -FLOOR_THICKNESS * 0.5f, 0.0f))
		* glm::scale(glm::mat4(1.0f), glm::vec3(FLOOR_SIZE, FLOOR_THICKNESS, FLOOR_SIZE));
	shader->setMat4("model", floor);
	shader->setVec3("objectColor", FLOOR_COLOR);
	shader->setVec3("topColor", FLOOR_COLOR);
	glDrawArrays(GL_TRIANGLES, 0, vertexCount);

	shader->setVec3("objectColor", WALL_COLOR);
	shader->setVec3("topColor", WALL_TOP_COLOR);
	for (const WallBox& w : walls) {
		glm::mat4 model = glm::translate(glm::mat4(1.0f), w.center) * glm::scale(glm::mat4(1.0f), w.size);
		shader->setMat4("model", model);
		glDrawArrays(GL_TRIANGLES, 0, vertexCount);
	}
}
