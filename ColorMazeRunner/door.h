#pragma once
#include <gl/glm/glm.hpp>

class Shader;

//--- 잠긴 문 (door.cpp): 열쇠를 갖고 문 앞에서 E -> 열쇠 하나 쓰고 문이 위로 올라가며 열림
void init_doors();
void update_doors(float dt);
void draw_doors(Shader* shader);
bool door_interact(const glm::vec3& playerPos);  //--- E: 가까운 닫힌 문이 있으면 처리하고 true (상자보다 먼저 확인)

//--- maze.cpp 충돌 검사에서 같이 씀: 닫혀 있는 문은 벽처럼 막음
bool door_blocked_xz(const glm::vec3& pos, float radius);  //--- 위에서 본 원 (플레이어)
bool door_hit_point(const glm::vec3& pos, float radius, glm::vec3& outPoint, glm::vec3& outNormal);  //--- 3D 구 (총알, C4)
