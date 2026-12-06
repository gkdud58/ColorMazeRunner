#include "ending.h"
#include "camera.h"
#include "Shader.h"
#include "sound.h"

#include <cmath>
#include <cstdio>
#include <vector>
#include <GL/glew.h>
#include <gl/glm/glm.hpp>
#include <gl/glm/gtc/matrix_transform.hpp>

namespace {
	//====================== 엔딩 조절은 여기서 ======================
	//--- 출구: 미로 위쪽(z = -100) 벽의 x 40~50 틈. 여기를 지나 미로 밖으로 나가면 엔딩
	const float EXIT_X_MIN = 38.0f, EXIT_X_MAX = 52.0f;
	const float EXIT_Z = -101.0f;

	const char* ENDING_SONG = "Resources/ending.mp3";  //--- 엔딩곡: Backrooms OST - The Word Becomes Flesh (Credits Track)
	const float ENDING_SONG_VOLUME = 0.7f;

	const float WALK_TIME = 1.6f;        //--- 출구 밖으로 걸어나가는 시간
	const float WALK_DIST = 7.0f;        //--- 걸어나가는 거리
	const float RISE_TIME = 5.0f;        //--- 위로 올라가며 내려다보게 되는 시간
	const float TOP_FOV = 60.0f;         //--- 다 올라갔을 때 시야각
	const float TOP_HEIGHT = 205.0f;     //--- 미로 전체(-100~100)가 화면에 들어오는 높이 (시야각 60 기준)
	const float CLEAR_SHOW_AT = WALK_TIME + RISE_TIME - 0.8f;  //--- 다 올라가기 조금 전에 CLEAR 글자 등장

	//--- 상태
	bool active = false;
	float endTime = 0.0f;       //--- 엔딩 시작 후 흐른 시간
	float playTime = 0.0f;      //--- 게임 시작부터 탈출까지 걸린 시간 (클리어 시간)
	glm::vec3 startPos, walkEnd;
	float startYaw = -90.0f, startPitch = 0.0f, startFov = 75.0f;
	Camera* camRef = nullptr;

	float clamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }
	float smooth(float t) { t = clamp01(t); return t * t * (3.0f - 2.0f * t); }
	float lerpf(float a, float b, float t) { return a + (b - a) * t; }

	//--- 5x7 픽셀 글자 (필요한 글자만). '#'가 칠해지는 칸
	struct Glyph { char c; const char* rows[7]; };
	const Glyph FONT[] = {
		{ 'C', { " ### ", "#   #", "#    ", "#    ", "#    ", "#   #", " ### " } },
		{ 'L', { "#    ", "#    ", "#    ", "#    ", "#    ", "#    ", "#####" } },
		{ 'E', { "#####", "#    ", "#    ", "#### ", "#    ", "#    ", "#####" } },
		{ 'A', { " ### ", "#   #", "#   #", "#####", "#   #", "#   #", "#   #" } },
		{ 'R', { "#### ", "#   #", "#   #", "#### ", "# #  ", "#  # ", "#   #" } },
		{ 'T', { "#####", "  #  ", "  #  ", "  #  ", "  #  ", "  #  ", "  #  " } },
		{ 'I', { " ### ", "  #  ", "  #  ", "  #  ", "  #  ", "  #  ", " ### " } },
		{ 'M', { "#   #", "## ##", "# # #", "# # #", "#   #", "#   #", "#   #" } },
		{ '0', { " ### ", "#   #", "#  ##", "# # #", "##  #", "#   #", " ### " } },
		{ '1', { "  #  ", " ##  ", "  #  ", "  #  ", "  #  ", "  #  ", " ### " } },
		{ '2', { " ### ", "#   #", "    #", "   # ", "  #  ", " #   ", "#####" } },
		{ '3', { "#####", "   # ", "  #  ", "   # ", "    #", "#   #", " ### " } },
		{ '4', { "   # ", "  ## ", " # # ", "#  # ", "#####", "   # ", "   # " } },
		{ '5', { "#####", "#    ", "#### ", "    #", "    #", "#   #", " ### " } },
		{ '6', { "  ## ", " #   ", "#    ", "#### ", "#   #", "#   #", " ### " } },
		{ '7', { "#####", "    #", "   # ", "  #  ", " #   ", " #   ", " #   " } },
		{ '8', { " ### ", "#   #", "#   #", " ### ", "#   #", "#   #", " ### " } },
		{ '9', { " ### ", "#   #", "#   #", " ####", "    #", "   # ", " ##  " } },
		{ ':', { "     ", "  #  ", "  #  ", "     ", "  #  ", "  #  ", "     " } },
	};

	const Glyph* findGlyph(char c) {
		for (const Glyph& g : FONT)
			if (g.c == c) return &g;
		return nullptr;  //--- 띄어쓰기 등은 빈칸
	}

	//--- 글자 하나 = 5칸 + 1칸 띄움
	float textWidth(const char* s, float px) {
		int n = 0;
		for (const char* p = s; *p; p++) n++;
		return n > 0 ? (n * 6 - 1) * px : 0.0f;
	}

	//--- 게임 물감 색 (CLEAR 글자마다 다른 색)
	const glm::vec3 LETTER_COLORS[] = {
		glm::vec3(1.0f, 0.37f, 0.47f), glm::vec3(1.0f, 0.55f, 0.26f), glm::vec3(1.0f, 0.79f, 0.24f),
		glm::vec3(0.36f, 0.78f, 0.42f), glm::vec3(0.24f, 0.76f, 0.83f),
	};

	GLuint quadVao = 0;
	Shader* hud = nullptr;

	void makeQuad() {
		float d[] = {
			0,0,0, 0,0,1,  1,0,0, 0,0,1,  1,1,0, 0,0,1,
			0,0,0, 0,0,1,  1,1,0, 0,0,1,  0,1,0, 0,0,1,
		};
		GLuint vbo;
		glGenVertexArrays(1, &quadVao);
		glBindVertexArray(quadVao);
		glGenBuffers(1, &vbo);
		glBindBuffer(GL_ARRAY_BUFFER, vbo);
		glBufferData(GL_ARRAY_BUFFER, sizeof(d), d, GL_STATIC_DRAW);
		glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)0);
		glEnableVertexAttribArray(0);
		glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 6 * sizeof(float), (void*)(3 * sizeof(float)));
		glEnableVertexAttribArray(1);
	}

	void rect(float x, float y, float w, float h, const glm::vec3& c) {
		hud->setMat4("model", glm::translate(glm::mat4(1.0f), glm::vec3(x, y, 0.0f)) * glm::scale(glm::mat4(1.0f), glm::vec3(w, h, 1.0f)));
		hud->setVec3("objectColor", c);
		hud->setVec3("topColor", c);
		glDrawArrays(GL_TRIANGLES, 0, 6);
	}

	//--- 글자 하나를 픽셀 네모로 그림. (x, y): 글자 왼쪽 아래, scale: 가운데 기준 크기 (튀어나오는 연출)
	void drawGlyph(char c, float x, float y, float px, const glm::vec3& color, float scale) {
		const Glyph* g = findGlyph(c);
		if (!g || scale <= 0.0f) return;
		float cx = x + 2.5f * px, cy = y + 3.5f * px;   //--- 글자 가운데
		float sp = px * scale;
		for (int r = 0; r < 7; r++)
			for (int k = 0; k < 5; k++) {
				if (g->rows[r][k] != '#') continue;
				float gx = cx + (k - 2.5f) * sp;
				float gy = cy + (3.5f - r - 1.0f) * sp;
				rect(gx + sp * 0.12f, gy - sp * 0.12f, sp * 0.9f, sp * 0.9f, glm::vec3(0.0f));  //--- 그림자
				rect(gx, gy, sp * 0.9f, sp * 0.9f, color);
			}
	}

	void drawText(const char* s, float x, float y, float px, const glm::vec3& color) {
		for (int i = 0; s[i]; i++)
			drawGlyph(s[i], x + i * 6 * px, y, px, color, 1.0f);
	}

	void start(Camera* cam) {
		active = true;
		endTime = 0.0f;
		camRef = cam;
		startPos = cam->position;
		walkEnd = startPos + glm::vec3(0.0f, 0.0f, -WALK_DIST);  //--- 출구는 -z 쪽
		startYaw = cam->yaw;
		startPitch = cam->pitch;
		startFov = cam->fov;
		cam->bobBlend = 0.0f;  //--- 걷는 흔들림 끔

		//--- 배경음악을 엔딩곡으로 바꾸고, 중간중간 나오던 웃음소리는 끔
		sound_play_bgm(ENDING_SONG, ENDING_SONG_VOLUME);
		sound_set_random("", 0.0f, 0.0f);
	}

	//--- 각도 보간 (yaw가 -90 근처로 가장 짧게 돌도록)
	float lerpAngle(float a, float b, float t) {
		float d = fmodf(b - a + 540.0f, 360.0f) - 180.0f;
		return a + d * t;
	}
}

void init_ending()
{
	active = false;
	endTime = 0.0f;
	playTime = 0.0f;
	if (quadVao == 0)
		makeQuad();
}

bool ending_active() { return active; }

bool update_ending(float dt, Camera* cam)
{
	if (!active) {
		playTime += dt;
		const glm::vec3& p = cam->position;
		if (p.z < EXIT_Z && p.x > EXIT_X_MIN && p.x < EXIT_X_MAX)
			start(cam);
		return active;
	}

	endTime += dt;

	if (endTime < WALK_TIME) {
		//--- 1) 출구 밖으로 걸어나가며 앞(-z)을 바라봄
		float t = smooth(endTime / WALK_TIME);
		cam->position = glm::mix(startPos, walkEnd, t);
		cam->yaw = lerpAngle(startYaw, -90.0f, t);
		cam->pitch = lerpf(startPitch, 0.0f, t);
		cam->fov = lerpf(startFov, 75.0f, t);
	}
	else {
		//--- 2) 위로 올라가면서 미로 가운데 위로 이동, 고개는 점점 아래로
		float t = clamp01((endTime - WALK_TIME) / RISE_TIME);
		float up = 1.0f - (1.0f - t) * (1.0f - t);   //--- 처음엔 빨리 올라가고 끝에서 천천히
		float slide = smooth(t);
		glm::vec3 top(0.0f, TOP_HEIGHT, 0.0f);
		cam->position = glm::vec3(lerpf(walkEnd.x, top.x, slide), lerpf(walkEnd.y, top.y, up), lerpf(walkEnd.z, top.z, slide));
		cam->yaw = -90.0f;                            //--- 화면 위쪽 = -z (미니맵과 같은 방향)
		cam->pitch = lerpf(0.0f, -89.5f, smooth(t * 1.15f));
		cam->fov = lerpf(75.0f, TOP_FOV, slide);
	}
	return true;
}

float ending_fog_scale()
{
	if (!active) return 1.0f;
	return 1.0f - smooth((endTime - WALK_TIME) / 2.5f);
}

glm::mat4 ending_projection(float aspect)
{
	float fov = camRef ? camRef->fov : TOP_FOV;
	return glm::perspective(glm::radians(fov), aspect, 0.05f, 1000.0f);
}

void draw_ending(Shader* shader, int screenW, int screenH)
{
	if (!active || endTime < CLEAR_SHOW_AT)
		return;
	float e = endTime - CLEAR_SHOW_AT;   //--- CLEAR 등장 후 흐른 시간

	hud = shader;
	hud->use();
	glViewport(0, 0, screenW, screenH);
	hud->setMat4("view", glm::mat4(1.0f));
	hud->setMat4("projection", glm::ortho(0.0f, (float)screenW, 0.0f, (float)screenH, -1.0f, 1.0f));
	hud->setInt("unlit", 1);
	hud->setBool("useTexture", false);
	glDisable(GL_DEPTH_TEST);
	glBindVertexArray(quadVao);

	float W = (float)screenW, H = (float)screenH;

	//--- 화면을 살짝 어둡게 (셰이더 알파가 항상 1이라 고정 알파로 섞음)
	glEnable(GL_BLEND);
	glBlendColor(0.0f, 0.0f, 0.0f, 0.5f * clamp01(e / 1.0f));
	glBlendFunc(GL_CONSTANT_ALPHA, GL_ONE_MINUS_CONSTANT_ALPHA);
	rect(0.0f, 0.0f, W, H, glm::vec3(0.0f));
	glDisable(GL_BLEND);
	glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

	//--- CLEAR: 글자마다 물감 색, 하나씩 통통 튀어나옴
	const char* word = "CLEAR";
	float px = H * 0.032f;                              //--- 글자 픽셀 하나 크기 (화면 높이에 맞춤)
	float wordW = textWidth(word, px);
	float x0 = (W - wordW) * 0.5f;
	float y0 = H * 0.55f;
	for (int i = 0; word[i]; i++) {
		float t = clamp01((e - 0.3f - i * 0.12f) / 0.35f);
		float scale = t <= 0.0f ? 0.0f : 1.0f + 0.35f * sinf(t * 3.14159f);   //--- 커졌다가 제자리로
		drawGlyph(word[i], x0 + i * 6 * px, y0, px, LETTER_COLORS[i], scale);
	}

	//--- 클리어 시간: TIME mm:ss
	if (e > 1.2f) {
		int total = (int)playTime;
		char buf[32];
		snprintf(buf, sizeof(buf), "TIME %02d:%02d", total / 60, total % 60);
		float sp = H * 0.012f;
		drawText(buf, (W - textWidth(buf, sp)) * 0.5f, y0 - H * 0.14f, sp, glm::vec3(1.0f));
	}

	glEnable(GL_DEPTH_TEST);
}
