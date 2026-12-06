#pragma once
#include <gl/glm/glm.hpp>

class Shader;

//--- C4 폭탄 (c4.cpp)
//--- 상자에서 주움(아이템 창) -> G로 던짐 -> 벽/바닥/몬스터에 붙어 삑삑 -> C4_FUSE_TIME 뒤 폭발 -> 주변 몬스터 피해
void init_c4();
void update_c4(float dt);
void draw_c4_world(Shader* shader);                                  //--- 설치된 C4 + 폭발 불꽃 (월드)

bool c4_throw(const glm::vec3& eyePos, const glm::vec3& front);        //--- 바라보는 방향으로 던짐 (개수는 아이템 창이 관리)

glm::mat4 c4_camera_shake(const glm::vec3& cameraPos);             //--- 폭발 근처면 화면 흔들림 (view 앞에 곱함)

void c4_draw_model(Shader* shader, const glm::mat4& model, bool ledOn = true);  //--- C4 모양 그리기 (상자 안 아이템 표시에도 씀)
