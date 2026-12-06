#pragma once
#include <gl/glm/glm.hpp>

class Shader;

//--- C4 폭탄 (c4.cpp)
//--- 상자에서 주움 -> G로 발밑에 설치 -> 삑삑 소리 나다가 C4_FUSE_TIME 뒤에 폭발 -> 주변 몬스터 피해
void init_c4();
void update_c4(float dt);
void draw_c4_world(Shader* shader);                                  //--- 설치된 C4 + 폭발 불꽃 (월드)
void draw_c4_hud(Shader* shader, int screenW, int screenH);          //--- 화면 왼쪽 아래에 가진 C4 개수만큼 아이콘

void c4_add(int count);                                              //--- 주웠을 때
int c4_count();
bool c4_throw(const glm::vec3& eyePos, const glm::vec3& front);        //--- G: 가진 게 있으면 바라보는 방향으로 던지고 true (벽/바닥/몬스터에 붙음)

void c4_draw_model(Shader* shader, const glm::mat4& model, bool ledOn = true);  //--- C4 모양 그리기 (상자 안 아이템 표시에도 씀)
