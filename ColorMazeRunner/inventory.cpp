#include "inventory.h"
#include "Shader.h"
#include "c4.h"
#include "sound.h"
#include "stb_image.h"  //--- 구현은 enemy.cpp에 있음 (STB_IMAGE_IMPLEMENTATION 한 곳만)

#include <cmath>
#include <cstdio>
#include <vector>
#include <GL/glew.h>
#include <gl/glm/glm.hpp>
#include <gl/glm/gtc/matrix_transform.hpp>

int player_hp();      //--- playmode.cpp
int player_max_hp();  //--- playmode.cpp
void draw_item_icon(Shader* shader, ItemType type, const glm::mat4& model);  //--- item.cpp
void minimap_reveal_area(const glm::vec3& center);  //--- playmode.cpp: 미니맵 30x30 밝히기

namespace {
	//====================== 아이템 창 조절은 여기서 ======================
	const int MAX_STACK = 99;          //--- 한 칸에 몇 개까지 쌓이는지
	const float BOTTOM_MARGIN = 30.0f; //--- 화면 아래에서 띄우는 거리

	//--- Resources/inventory.png: 5칸짜리 인벤토리 바 그림 한 장 (1020x220, 칸 5개가 이미 그려져 있음)
	const float HOTBAR_HEIGHT = 100.0f;                      //--- 화면에 보일 높이
	const float HOTBAR_ASPECT = 1020.0f / 220.0f;            //--- 원본 가로세로 비율
	const float HOTBAR_WIDTH = HOTBAR_HEIGHT * HOTBAR_ASPECT;
	const float SLOT_W = HOTBAR_WIDTH / INVENTORY_SLOTS;     //--- 칸 하나 너비
	const float SLOT_INNER_PAD = SLOT_W * 0.14f;             //--- 칸 테두리 안쪽으로 아이콘을 그릴 여백

	const glm::vec3 SELECT_BORDER = glm::vec3(1.0f, 0.85f, 0.2f);
	const glm::vec3 NUMBER_COLOR = glm::vec3(0.75f, 0.75f, 0.78f);
	const glm::vec3 COUNT_COLOR = glm::vec3(1.0f, 1.0f, 1.0f);

	//--- 무지개 물감
	const float RAINBOW_DURATION = 8.0f;   //--- 한 개 쓰면 몇 초 동안 효과
	const float RAINBOW_MAX = 24.0f;       //--- 연달아 쓰면 시간이 쌓이는데 최대 이만큼
	const float RAINBOW_BAR_H = 12.0f;     //--- 아이템 창 위에 남은 시간 막대
	float rainbowTime = 0.0f;
	float hudTime = 0.0f;                  //--- 막대 무지개 색 흐르게

	glm::vec3 hueColor(float h) {
		h = h - floorf(h);
		return glm::clamp(glm::vec3(fabsf(h * 6 - 3) - 1, 2 - fabsf(h * 6 - 2), 2 - fabsf(h * 6 - 4)), 0.0f, 1.0f);
	}

	struct Slot { ItemType type; int count; };
	Slot slots[INVENTORY_SLOTS];
	int selected = 0;

	bool adminItems = false;                 //--- 관리자 모드: 아이템이 안 줄어듦
	Slot savedSlots[INVENTORY_SLOTS];        //--- 관리자 모드 켜기 전 아이템 (끄면 돌려놓음)
	const ItemType ADMIN_ITEMS[] = { ITEM_C4, ITEM_KEY, ITEM_RAINBOW, ITEM_LANTERN };

	GLuint quadVao = 0;
	Shader* hud = nullptr;  //--- 그리는 동안만 씀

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

	//--- 화면 좌표(왼쪽 아래 기준)에 사각형 하나
	void rect(float x, float y, float w, float h, const glm::vec3& c) {
		hud->setMat4("model", glm::translate(glm::mat4(1.0f), glm::vec3(x, y, 0.0f)) * glm::scale(glm::mat4(1.0f), glm::vec3(w, h, 1.0f)));
		hud->setVec3("objectColor", c);
		hud->setVec3("topColor", c);
		glBindVertexArray(quadVao);
		glDrawArrays(GL_TRIANGLES, 0, 6);
	}

	//--- 텍스처(HUD 그림)를 그릴 때 쓰는 사각형: pos(3)+normal(3)+uv(2). uv는 그릴 때마다 바뀜
	GLuint texQuadVao = 0, texQuadVbo = 0;

	void makeTexQuad() {
		glGenVertexArrays(1, &texQuadVao);
		glBindVertexArray(texQuadVao);
		glGenBuffers(1, &texQuadVbo);
		glBindBuffer(GL_ARRAY_BUFFER, texQuadVbo);
		glBufferData(GL_ARRAY_BUFFER, 6 * 8 * sizeof(float), nullptr, GL_DYNAMIC_DRAW);
		glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)0);
		glEnableVertexAttribArray(0);
		glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)(3 * sizeof(float)));
		glEnableVertexAttribArray(1);
		glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (void*)(6 * sizeof(float)));
		glEnableVertexAttribArray(2);
	}

	GLuint loadHudTexture(const char* path) {
		int w, h, ch;
		stbi_set_flip_vertically_on_load(true);
		unsigned char* data = stbi_load(path, &w, &h, &ch, 0);
		if (!data) {
			printf("[hud] 텍스처 로드 실패: %s\n", path);
			return 0;
		}
		GLenum format = (ch == 4) ? GL_RGBA : GL_RGB;
		GLuint tex;
		glGenTextures(1, &tex);
		glBindTexture(GL_TEXTURE_2D, tex);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
		glTexImage2D(GL_TEXTURE_2D, 0, format, w, h, 0, format, GL_UNSIGNED_BYTE, data);
		stbi_image_free(data);
		return tex;
	}

	//--- 화면 사각형(x,y,w,h)에 텍스처의 uvMin~uvMax 부분을 그림. tint를 곱해서 색을 바꿀 수 있음 (기본은 원본 그대로)
	void texRect(float x, float y, float w, float h, GLuint texture, glm::vec2 uvMin, glm::vec2 uvMax, const glm::vec3& tint = glm::vec3(1.0f)) {
		float d[] = {
			0,0,0, 0,0,1, uvMin.x,uvMin.y,
			1,0,0, 0,0,1, uvMax.x,uvMin.y,
			1,1,0, 0,0,1, uvMax.x,uvMax.y,
			0,0,0, 0,0,1, uvMin.x,uvMin.y,
			1,1,0, 0,0,1, uvMax.x,uvMax.y,
			0,1,0, 0,0,1, uvMin.x,uvMax.y,
		};
		glBindBuffer(GL_ARRAY_BUFFER, texQuadVbo);
		glBufferSubData(GL_ARRAY_BUFFER, 0, sizeof(d), d);

		hud->setMat4("model", glm::translate(glm::mat4(1.0f), glm::vec3(x, y, 0.0f)) * glm::scale(glm::mat4(1.0f), glm::vec3(w, h, 1.0f)));
		hud->setVec3("objectColor", tint);
		hud->setBool("useTexture", true);
		hud->setInt("outTexture", 0);
		glActiveTexture(GL_TEXTURE0);
		glBindTexture(GL_TEXTURE_2D, texture);

		glBindVertexArray(texQuadVao);
		glDrawArrays(GL_TRIANGLES, 0, 6);

		hud->setBool("useTexture", false);  //--- 이후 rect() 호출에 영향 안 주게 되돌림
	}

	//--- 사각형(x,y,w,h) 테두리만 두께 t로 그림 (안쪽은 비워둬서 밑에 깔린 그림이 그대로 보임)
	void drawOutline(float x, float y, float w, float h, float t, const glm::vec3& c) {
		rect(x - t, y - t, w + t * 2, t, c);
		rect(x - t, y + h, w + t * 2, t, c);
		rect(x - t, y, t, h, c);
		rect(x + w, y, t, h, c);
	}

	//--- 7세그먼트 숫자 하나 (글꼴이 없어서 막대 7개로 그림). (x, y)는 왼쪽 아래, h는 높이
	void digit(int n, float x, float y, float h, const glm::vec3& c) {
		static const unsigned char SEG[10] = {
			//  gfedcba
			0b0111111, 0b0000110, 0b1011011, 0b1001111, 0b1100110,
			0b1101101, 0b1111101, 0b0000111, 0b1111111, 0b1101111,
		};
		float w = h * 0.55f, t = h * 0.13f, half = h * 0.5f;
		unsigned char s = SEG[n % 10];
		if (s & 0x01) rect(x, y + h - t, w, t, c);              //--- a 위
		if (s & 0x02) rect(x + w - t, y + half, t, half, c);    //--- b 오른쪽 위
		if (s & 0x04) rect(x + w - t, y, t, half, c);           //--- c 오른쪽 아래
		if (s & 0x08) rect(x, y, w, t, c);                      //--- d 아래
		if (s & 0x10) rect(x, y, t, half, c);                   //--- e 왼쪽 아래
		if (s & 0x20) rect(x, y + half, t, half, c);            //--- f 왼쪽 위
		if (s & 0x40) rect(x, y + half - t * 0.5f, w, t, c);    //--- g 가운데
	}

	//--- 오른쪽 끝을 right에 맞춰서 숫자 (0~99)
	void number(int n, float right, float y, float h, const glm::vec3& c) {
		float w = h * 0.55f, gap = h * 0.18f;
		if (n >= 10) {
			digit(n % 10, right - w, y, h, c);
			digit(n / 10, right - w * 2 - gap, y, h, c);
		}
		else
			digit(n, right - w, y, h, c);
	}

	//--- HUD 그림 텍스처 (init_inventory에서 로드)
	GLuint heartTex = 0, hotbarTex = 0;

	//--- 마크 스타일 체력 하트: Resources/HPbar.png (810x90, 꽉 찬 빨간 하트 10개가 가로로 나열됨) =====
	const float HEART_CELL_ASPECT = 81.0f / 90.0f;   //--- 원본 하트 한 칸의 가로세로 비율
	const float HEART_DISPLAY_H = 40.0f;             //--- 화면에 보일 하트 높이
	const float HEART_DISPLAY_W = HEART_DISPLAY_H * HEART_CELL_ASPECT;
	const float HEART_GAP = 4.0f;
	const int HEARTS_TOTAL = 10;                     //--- 하트 한 개 = 체력 10 (최대 체력 100 기준)
	const glm::vec3 HEART_EMPTY_TINT = glm::vec3(0.12f, 0.12f, 0.13f);  //--- 빈 부분은 사라지는 대신 테두리 색과 같은 톤으로

	//--- 하트 한 줄 그리기 (왼쪽부터). centerX: 전체 줄의 가운데가 올 x좌표
	//--- 하트 모양(테두리)은 항상 그리고, 깎인 만큼 안쪽 빨간색만 테두리 색(HEART_EMPTY_TINT)으로 바뀜
	void drawHealthBar(float centerX, float y) {
		float total = HEARTS_TOTAL * HEART_DISPLAY_W + (HEARTS_TOTAL - 1) * HEART_GAP;
		float x0 = centerX - total * 0.5f;
		int hp = player_hp();
		int maxHp = player_max_hp();
		int hpPerHeart = maxHp / HEARTS_TOTAL;  //--- 기본 100/10 = 10

		for (int i = 0; i < HEARTS_TOTAL; i++) {
			int heartHp = hp - i * hpPerHeart;
			float hx = x0 + i * (HEART_DISPLAY_W + HEART_GAP);
			float u0 = i / (float)HEARTS_TOTAL, u1 = (i + 1) / (float)HEARTS_TOTAL;

			if (heartHp >= hpPerHeart) {
				//--- 꽉 찬 하트: 원본 그대로
				texRect(hx, y, HEART_DISPLAY_W, HEART_DISPLAY_H, heartTex, glm::vec2(u0, 0.0f), glm::vec2(u1, 1.0f));
			}
			else if (heartHp > 0) {
				//--- 절반만 남음: 왼쪽 절반은 원본, 오른쪽 절반은 빈 색
				float uHalf = u0 + (u1 - u0) * 0.5f;
				texRect(hx, y, HEART_DISPLAY_W * 0.5f, HEART_DISPLAY_H, heartTex, glm::vec2(u0, 0.0f), glm::vec2(uHalf, 1.0f));
				texRect(hx + HEART_DISPLAY_W * 0.5f, y, HEART_DISPLAY_W * 0.5f, HEART_DISPLAY_H, heartTex, glm::vec2(uHalf, 0.0f), glm::vec2(u1, 1.0f), HEART_EMPTY_TINT);
			}
			else {
				//--- 다 깎임: 하트 모양은 남기고 전체를 빈 색으로
				texRect(hx, y, HEART_DISPLAY_W, HEART_DISPLAY_H, heartTex, glm::vec2(u0, 0.0f), glm::vec2(u1, 1.0f), HEART_EMPTY_TINT);
			}
		}
	}

	//--- 칸 안에 아이템을 실제 3D 모델로 그림 (직각투영이라 2D 아이콘처럼 보임). (x, y, s): 칸 안쪽 영역(화면 좌표, 왼쪽 아래 기준)
	//--- model/view는 2D HUD용으로 설정돼 있으므로, 그리는 동안만 3D용으로 바꿔 쓰고 끝나면 되돌림
	void drawIcon(ItemType type, float x, float y, float s) {
		if (type == ITEM_NONE)
			return;

		GLint prevViewport[4];
		glGetIntegerv(GL_VIEWPORT, prevViewport);

		int px = (int)x, py = (int)y, psize = (int)s;
		glViewport(px, py, psize, psize);
		glEnable(GL_SCISSOR_TEST);
		glScissor(px, py, psize, psize);
		glClear(GL_DEPTH_BUFFER_BIT);
		glEnable(GL_DEPTH_TEST);

		//--- 위에서 비스듬히 내려다보는 각도로 직각투영 (아이템마다 drawLootItem에서 이미 ~1.6 크기로 맞춰둠)
		glm::vec3 eye = glm::normalize(glm::vec3(1.0f, 1.3f, 1.0f)) * 10.0f;
		hud->setMat4("view", glm::lookAt(eye, glm::vec3(0.0f), glm::vec3(0.0f, 1.0f, 0.0f)));
		hud->setMat4("projection", glm::ortho(-1.3f, 1.3f, -1.3f, 1.3f, 0.1f, 30.0f));
		hud->setVec3("lightPos", eye);
		hud->setVec3("lightColor", glm::vec3(1.0f));
		hud->setVec3("viewPos", eye);
		hud->setBool("lightOn", true);
		hud->setInt("unlit", 0);

		//--- 칸 안에 여유 있게 보이도록 살짝 축소
		glm::mat4 model = glm::rotate(glm::mat4(1.0f), glm::radians(35.0f), glm::vec3(0.0f, 1.0f, 0.0f))
			* glm::scale(glm::mat4(1.0f), glm::vec3(1.3f));
		draw_item_icon(hud, type, model);

		//--- HUD 2D 그리기로 되돌림
		glDisable(GL_DEPTH_TEST);
		glDisable(GL_SCISSOR_TEST);
		glViewport(prevViewport[0], prevViewport[1], prevViewport[2], prevViewport[3]);
		hud->setMat4("view", glm::mat4(1.0f));
		hud->setMat4("projection", glm::ortho(0.0f, (float)prevViewport[2], 0.0f, (float)prevViewport[3], -1.0f, 1.0f));
		hud->setInt("unlit", 1);
	}

	//--- 아이템을 실제로 쓰기. 쓰였으면 true (그때 개수가 하나 줄어듦)
	bool useItem(ItemType type, const glm::vec3& eyePos, const glm::vec3& front) {
		switch (type) {
		case ITEM_C4: return c4_throw(eyePos, front);
		case ITEM_RAINBOW:
			rainbowTime = fminf(rainbowTime + RAINBOW_DURATION, RAINBOW_MAX);
			return true;
		case ITEM_LANTERN:
			minimap_reveal_area(eyePos);  //--- 지금 서 있는 자리 기준 xz 30x30이 미니맵에서 밝혀짐
			return true;
		//--- 열쇠는 문에서 inventory_remove로 씀
		default:      return false;
		}
	}
}

void init_inventory()
{
	for (Slot& s : slots) s = { ITEM_NONE, 0 };
	selected = 0;
	adminItems = false;
	if (quadVao == 0)
		makeQuad();
	if (texQuadVao == 0) {
		makeTexQuad();
		heartTex = loadHudTexture("Resources/HPbar.png");
		hotbarTex = loadHudTexture("Resources/inventory.png");
	}
}

bool inventory_add(ItemType type, int count)
{
	//--- 1) 같은 아이템이 있는 칸에 먼저 쌓기
	for (Slot& s : slots) {
		if (s.type == type && s.count < MAX_STACK) {
			int room = MAX_STACK - s.count;
			int put = count < room ? count : room;
			s.count += put;
			count -= put;
			if (count == 0) return true;
		}
	}
	//--- 2) 남은 건 빈 칸에
	for (Slot& s : slots) {
		if (s.type == ITEM_NONE) {
			int put = count < MAX_STACK ? count : MAX_STACK;
			s = { type, put };
			count -= put;
			if (count == 0) return true;
		}
	}
	return false;  //--- 꽉 참
}

int inventory_count(ItemType type)
{
	int n = 0;
	for (const Slot& s : slots)
		if (s.type == type) n += s.count;
	return n;
}

bool inventory_remove(ItemType type, int count)
{
	if (inventory_count(type) < count)
		return false;
	if (adminItems)
		return true;  //--- 관리자 모드: 써도 안 줄어듦
	for (Slot& s : slots) {
		if (s.type != type) continue;
		int take = count < s.count ? count : s.count;
		s.count -= take;
		count -= take;
		if (s.count == 0) s = { ITEM_NONE, 0 };
		if (count == 0) break;
	}
	return true;
}

void update_inventory(float dt)
{
	hudTime += dt;
	if (rainbowTime > 0.0f)
		rainbowTime = fmaxf(0.0f, rainbowTime - dt);
}

bool rainbow_active()
{
	return rainbowTime > 0.0f;
}

void inventory_set_admin(bool on)
{
	if (on == adminItems)
		return;
	if (on) {
		for (int i = 0; i < INVENTORY_SLOTS; i++) savedSlots[i] = slots[i];
		for (int i = 0; i < INVENTORY_SLOTS; i++) slots[i] = { ITEM_NONE, 0 };
		int n = (int)(sizeof(ADMIN_ITEMS) / sizeof(ADMIN_ITEMS[0]));
		for (int i = 0; i < n && i < INVENTORY_SLOTS; i++)
			slots[i] = { ADMIN_ITEMS[i], MAX_STACK };  //--- 1: C4, 2: 열쇠, 3: 무지개 물감, 4: 조명
	}
	else {
		for (int i = 0; i < INVENTORY_SLOTS; i++) slots[i] = savedSlots[i];
	}
	adminItems = on;
}

void inventory_select(int slot)
{
	if (slot < 0 || slot >= INVENTORY_SLOTS || slot == selected)
		return;
	selected = slot;
}

void inventory_use(const glm::vec3& eyePos, const glm::vec3& front)
{
	Slot& s = slots[selected];
	if (s.type == ITEM_NONE || s.count <= 0)
		return;
	if (!useItem(s.type, eyePos, front))
		return;
	if (adminItems)
		return;  //--- 관리자 모드: 써도 안 줄어듦
	if (--s.count <= 0)
		s = { ITEM_NONE, 0 };
}

void draw_inventory(Shader* shader, int screenW, int screenH)
{
	hud = shader;
	shader->setMat4("view", glm::mat4(1.0f));
	shader->setMat4("projection", glm::ortho(0.0f, (float)screenW, 0.0f, (float)screenH, -1.0f, 1.0f));
	shader->setInt("unlit", 1);
	shader->setBool("useTexture", false);
	glDisable(GL_DEPTH_TEST);

	float x0 = (screenW - HOTBAR_WIDTH) * 0.5f;
	float y = BOTTOM_MARGIN;

	//--- inventory.png 한 장을 그대로 늘려서 그림 (칸 5개가 이미 그려져 있음)
	texRect(x0, y, HOTBAR_WIDTH, HOTBAR_HEIGHT, hotbarTex, glm::vec2(0.0f), glm::vec2(1.0f));

	for (int i = 0; i < INVENTORY_SLOTS; i++) {
		float x = x0 + i * SLOT_W;
		bool sel = (i == selected);

		if (sel)
			drawOutline(x, y, SLOT_W, HOTBAR_HEIGHT, 3.0f, SELECT_BORDER);

		drawIcon(slots[i].type, x + SLOT_INNER_PAD, y + SLOT_INNER_PAD, SLOT_W - SLOT_INNER_PAD * 2);

		//--- 왼쪽 위: 칸 번호, 오른쪽 아래: 개수 (2개 이상일 때)
		digit(i + 1, x + 7, y + HOTBAR_HEIGHT - 7 - 18, 18, sel ? SELECT_BORDER : NUMBER_COLOR);
		if (slots[i].count > 1)
			number(slots[i].count, x + SLOT_W - 7, y + 7, 24, COUNT_COLOR);
	}

	//--- 마크처럼 인벤토리 바로 위에 체력 하트
	drawHealthBar(screenW * 0.5f, y + HOTBAR_HEIGHT + 16.0f);

	//--- 무지개 물감 효과 중: 하트 줄보다 더 위에 남은 시간 막대 (무지개 색이 흐름, 줄어듦)
	if (rainbowTime > 0.0f) {
		float by = y + HOTBAR_HEIGHT + 16.0f + HEART_DISPLAY_H + 10.0f;
		rect(x0 - 3, by - 3, HOTBAR_WIDTH + 6, RAINBOW_BAR_H + 6, glm::vec3(0.05f));
		float w = HOTBAR_WIDTH * fminf(rainbowTime / RAINBOW_DURATION, 1.0f);  //--- 8초 이상이면 꽉 찬 막대
		const int SEG = 24;
		for (int k = 0; k < SEG; k++) {
			float sx = x0 + w * k / SEG;
			rect(sx, by, w / SEG + 0.5f, RAINBOW_BAR_H, hueColor(k / (float)SEG - hudTime * 0.6f));
		}
		//--- 8초 넘게 쌓였으면 쌓인 만큼 위에 얇은 흰 막대
		if (rainbowTime > RAINBOW_DURATION) {
			float extra = HOTBAR_WIDTH * fminf((rainbowTime - RAINBOW_DURATION) / (RAINBOW_MAX - RAINBOW_DURATION), 1.0f);
			rect(x0, by + RAINBOW_BAR_H + 4, extra, 4, glm::vec3(1.0f));
		}
	}

	glEnable(GL_DEPTH_TEST);
	shader->setInt("unlit", 0);
	hud = nullptr;
}
