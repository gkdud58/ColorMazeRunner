#pragma once
#include <gl/glm/glm.hpp>

class Shader;

//--- 아이템 창 (inventory.cpp): 화면 아래 가운데 1~5번 칸
//--- 숫자키 1~5로 칸 고르기, G로 고른 칸의 아이템 사용

enum ItemType { ITEM_NONE, ITEM_C4, ITEM_KEY, ITEM_LANTERN, ITEM_RAINBOW };  //--- 새 아이템은 여기에 추가 -> inventory.cpp의 useItem, item.cpp의 drawLootItem에 한 줄씩 (칸 아이콘은 drawLootItem의 3D 모델을 그대로 씀)

const int INVENTORY_SLOTS = 5;

void init_inventory();
bool inventory_add(ItemType type, int count = 1);  //--- 같은 아이템 칸에 쌓고, 없으면 빈 칸에. 꽉 차서 못 넣으면 false
void inventory_select(int slot);                   //--- 0 ~ 4
int inventory_count(ItemType type);                 //--- 그 아이템을 몇 개 갖고 있는지 (문 열 때 열쇠 확인 등)
bool inventory_remove(ItemType type, int count = 1); //--- 갖고 있으면 빼고 true (열쇠로 문 열 때 등)
void inventory_use(const glm::vec3& eyePos, const glm::vec3& front);  //--- 고른 칸의 아이템 사용 (G)
void update_inventory(float dt);
void draw_inventory(Shader* shader, int screenW, int screenH);

//--- 무지개 물감 효과: 쓰면 RAINBOW_DURATION초 동안 아무 색으로 쏴도 몬스터에게 피해가 들어감
bool rainbow_active();

//--- 관리자 모드(M): 켜면 모든 아이템을 꽉 채우고 써도 안 줄어듦, 끄면 원래 갖고 있던 걸로 돌아감 (테스트용)
void inventory_set_admin(bool on);
