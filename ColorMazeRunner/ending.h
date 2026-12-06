#pragma once
#include <gl/glm/glm.hpp>

class Camera;
class Shader;

// 엔딩: 출구로 나가면 카메라가 올라가 미로를 내려다보고 CLEAR, 클리어 시간
void init_ending();
bool update_ending(float dt, Camera* cam);   // 엔딩 중이면 true (다른 조작/AI 멈춤)
bool ending_active();
float ending_fog_scale();                     // 엔딩 때 안개 걷기 (1: 원래 -> 0: 없음)
glm::mat4 ending_projection(float aspect);    // 엔딩 중 far를 늘린 원근투영
void draw_ending(Shader* shader, int screenW, int screenH);  // CLEAR 글자, 시간
