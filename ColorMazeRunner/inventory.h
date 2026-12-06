#pragma once
#include <gl/glm/glm.hpp>

class Shader;

// 아이템 창 (inventory.cpp): 화면 아래 가운데 1~5번 칸
// 숫자키 1~5로 칸 고르기, G로 고른 칸의 아이템 사용

enum ItemType { ITEM_NONE, ITEM_C4, ITEM_KEY, ITEM_LANTERN, ITEM_RAINBOW };  // 새 아이템 추가: useItem, drawLootItem에 한 줄씩

const int INVENTORY_SLOTS = 5;

void init_inventory();
bool inventory_add(ItemType type, int count = 1);  // 같은 칸에 쌓고, 없으면 빈 칸에. 꽉 차면 false
void inventory_select(int slot);                   // 0 ~ 4
int inventory_count(ItemType type);                 // 갖고 있는 개수
bool inventory_remove(ItemType type, int count = 1); // 갖고 있으면 빼고 true
void inventory_use(const glm::vec3& eyePos, const glm::vec3& front);  // 고른 칸의 아이템 사용 (G)
void update_inventory(float dt);
void draw_inventory(Shader* shader, int screenW, int screenH);

// 무지개 물감 효과: 쓰면 RAINBOW_DURATION초 동안 아무 색으로 쏴도 몬스터에게 피해가 들어감
bool rainbow_active();

// 관리자 모드(M, 테스트용): 켜면 아이템 꽉 채우고 안 줄어듦
void inventory_set_admin(bool on);
