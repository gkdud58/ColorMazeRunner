#pragma once
#include <gl/glm/glm.hpp>

class Shader;

//--- 포탈 (portal.cpp): 맵 그림의 파란 세모 2개, 파란 동그라미 2개
//--- 같은 모양끼리 연결돼 있어서, 포탈 위에 올라서면 짝 포탈로 순간이동 (양방향)
void init_portals();
void update_portals(float dt, glm::vec3& playerPos);  //--- 플레이어가 포탈에 닿으면 playerPos의 x, z를 짝 포탈로 바꿈
void draw_portals(Shader* shader);
