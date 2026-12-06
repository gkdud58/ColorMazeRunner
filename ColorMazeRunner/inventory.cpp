#include "inventory.h"
#include "Shader.h"
#include "c4.h"
#include "sound.h"

#include <cmath>
#include <vector>
#include <GL/glew.h>
#include <gl/glm/glm.hpp>
#include <gl/glm/gtc/matrix_transform.hpp>

namespace {
	//====================== 아이템 창 조절은 여기서 ======================
	const int MAX_STACK = 99;          //--- 한 칸에 몇 개까지 쌓이는지
	const float SLOT_SIZE = 90.0f;     //--- 칸 크기 (픽셀)
	const float SLOT_GAP = 12.0f;      //--- 칸 사이 간격
	const float BOTTOM_MARGIN = 30.0f; //--- 화면 아래에서 띄우는 거리

	const glm::vec3 SLOT_BG = glm::vec3(0.12f, 0.12f, 0.14f);
	const glm::vec3 SLOT_BORDER = glm::vec3(0.35f, 0.35f, 0.38f);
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

	//--- 칸 안에 아이템 그림 (x, y, s: 칸 안쪽 영역)
	void drawIcon(ItemType type, float x, float y, float s) {
		switch (type) {
		case ITEM_C4: {
			//--- 본체 + 검은 띠 2줄 + 빨간 LED
			float w = s * 0.72f, h = s * 0.45f;
			float bx = x + (s - w) * 0.5f, by = y + (s - h) * 0.5f;
			rect(bx - 2, by - 2, w + 4, h + 4, glm::vec3(0.05f));
			rect(bx, by, w, h, glm::vec3(0.62f, 0.58f, 0.42f));
			rect(bx + w * 0.22f, by, w * 0.09f, h, glm::vec3(0.08f));
			rect(bx + w * 0.69f, by, w * 0.09f, h, glm::vec3(0.08f));
			rect(bx + w * 0.42f, by + h * 0.55f, w * 0.14f, w * 0.14f, glm::vec3(0.9f, 0.05f, 0.05f));
			break;
		}
		case ITEM_KEY: {
			//--- 고리(가운데 뚫림) + 막대 + 톱니 2개, 금색
			glm::vec3 gold(1.0f, 0.82f, 0.2f), dark(0.55f, 0.42f, 0.08f);
			float r = s * 0.34f, cx = x + s * 0.08f, cy = y + (s - r) * 0.5f;
			rect(cx - 2, cy - 2, r + 4, r + 4, dark);
			rect(cx, cy, r, r, gold);
			rect(cx + r * 0.3f, cy + r * 0.3f, r * 0.4f, r * 0.4f, SLOT_BG);
			float sy = cy + r * 0.38f, sh = r * 0.24f;
			rect(cx + r, sy, s * 0.52f, sh, gold);
			rect(cx + r + s * 0.30f, sy - sh * 1.3f, sh, sh * 1.3f, gold);
			rect(cx + r + s * 0.42f, sy - sh * 1.3f, sh, sh * 1.3f, gold);
			break;
		}
		case ITEM_LANTERN: {
			//--- 손잡이 + 위 뚜껑 + 노란 불빛 유리 + 아래 받침
			glm::vec3 metal(0.35f, 0.3f, 0.25f), glow(1.0f, 0.85f, 0.35f);
			float w = s * 0.46f, bx = x + (s - w) * 0.5f;
			rect(bx + w * 0.3f, y + s * 0.86f, w * 0.4f, s * 0.08f, metal);
			rect(bx - 3, y + s * 0.74f, w + 6, s * 0.1f, metal);
			rect(bx, y + s * 0.2f, w, s * 0.54f, glow);
			rect(bx + w * 0.45f, y + s * 0.2f, w * 0.1f, s * 0.54f, metal);
			rect(bx - 3, y + s * 0.1f, w + 6, s * 0.1f, metal);
			break;
		}
		case ITEM_RAINBOW: {
			//--- 무지개 7줄 물감 통
			const glm::vec3 C[7] = {
				{0.9f,0.1f,0.1f}, {1.0f,0.5f,0.0f}, {1.0f,0.9f,0.1f}, {0.2f,0.8f,0.2f},
				{0.1f,0.5f,1.0f}, {0.2f,0.2f,0.7f}, {0.6f,0.2f,0.8f} };
			float w = s * 0.56f, bx = x + (s - w) * 0.5f, by = y + s * 0.12f, h = s * 0.62f;
			rect(bx - 3, by - 3, w + 6, h + 6, glm::vec3(0.9f));
			for (int k = 0; k < 7; k++)
				rect(bx, by + h * (6 - k) / 7.0f, w, h / 7.0f + 0.5f, C[k]);
			rect(bx + w * 0.2f, by + h + 3, w * 0.6f, s * 0.1f, glm::vec3(0.85f));  //--- 뚜껑
			break;
		}
		default:
			break;
		}
	}

	//--- 아이템을 실제로 쓰기. 쓰였으면 true (그때 개수가 하나 줄어듦)
	bool useItem(ItemType type, const glm::vec3& eyePos, const glm::vec3& front) {
		switch (type) {
		case ITEM_C4: return c4_throw(eyePos, front);
		case ITEM_RAINBOW:
			rainbowTime = fminf(rainbowTime + RAINBOW_DURATION, RAINBOW_MAX);
			return true;
		//--- 열쇠는 문에서 inventory_remove로 씀. 조명은 효과가 정해지면 여기에 추가
		default:      return false;
		}
	}
}

void init_inventory()
{
	for (Slot& s : slots) s = { ITEM_NONE, 0 };
	selected = 0;
	if (quadVao == 0)
		makeQuad();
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

	float total = INVENTORY_SLOTS * SLOT_SIZE + (INVENTORY_SLOTS - 1) * SLOT_GAP;
	float x0 = (screenW - total) * 0.5f;
	float y = BOTTOM_MARGIN;

	for (int i = 0; i < INVENTORY_SLOTS; i++) {
		float x = x0 + i * (SLOT_SIZE + SLOT_GAP);
		bool sel = (i == selected);
		float b = sel ? 5.0f : 3.0f;  //--- 테두리 두께

		rect(x - b, y - b, SLOT_SIZE + b * 2, SLOT_SIZE + b * 2, sel ? SELECT_BORDER : SLOT_BORDER);
		rect(x, y, SLOT_SIZE, SLOT_SIZE, SLOT_BG);

		float pad = SLOT_SIZE * 0.12f;
		drawIcon(slots[i].type, x + pad, y + pad, SLOT_SIZE - pad * 2);

		//--- 왼쪽 위: 칸 번호, 오른쪽 아래: 개수 (2개 이상일 때)
		digit(i + 1, x + 7, y + SLOT_SIZE - 7 - 18, 18, sel ? SELECT_BORDER : NUMBER_COLOR);
		if (slots[i].count > 1)
			number(slots[i].count, x + SLOT_SIZE - 7, y + 7, 24, COUNT_COLOR);
	}

	//--- 무지개 물감 효과 중: 아이템 창 위에 남은 시간 막대 (무지개 색이 흐름, 줄어듦)
	if (rainbowTime > 0.0f) {
		float by = y + SLOT_SIZE + 18.0f;
		rect(x0 - 3, by - 3, total + 6, RAINBOW_BAR_H + 6, glm::vec3(0.05f));
		float w = total * fminf(rainbowTime / RAINBOW_DURATION, 1.0f);  //--- 8초 이상이면 꽉 찬 막대
		const int SEG = 24;
		for (int k = 0; k < SEG; k++) {
			float sx = x0 + w * k / SEG;
			rect(sx, by, w / SEG + 0.5f, RAINBOW_BAR_H, hueColor(k / (float)SEG - hudTime * 0.6f));
		}
		//--- 8초 넘게 쌓였으면 쌓인 만큼 위에 얇은 흰 막대
		if (rainbowTime > RAINBOW_DURATION) {
			float extra = total * fminf((rainbowTime - RAINBOW_DURATION) / (RAINBOW_MAX - RAINBOW_DURATION), 1.0f);
			rect(x0, by + RAINBOW_BAR_H + 4, extra, 4, glm::vec3(1.0f));
		}
	}

	glEnable(GL_DEPTH_TEST);
	shader->setInt("unlit", 0);
	hud = nullptr;
}
