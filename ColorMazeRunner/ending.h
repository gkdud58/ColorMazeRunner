#pragma once
#include <gl/glm/glm.hpp>

class Camera;
class Shader;

//--- 엔딩 (ending.cpp): 위쪽 출구로 미로를 빠져나가면 시작
//---   1) 출구 밖으로 몇 걸음 걸어나감  2) 카메라가 위로 올라가 미로 전체를 내려다봄
//---   3) 엔딩곡이 나오면서 CLEAR 글자와 클리어 시간이 뜸
void init_ending();
bool update_ending(float dt, Camera* cam);   //--- 매 프레임 (게임 중). 엔딩 중이면 true -> 다른 조작/AI는 멈춤
bool ending_active();
float ending_fog_scale();                     //--- 엔딩 때 안개를 걷어서 위에서 미로가 잘 보이게 (1: 원래대로 -> 0: 없음)
glm::mat4 ending_projection(float aspect);    //--- 엔딩 중 원근투영 (멀리까지 보이게 far를 늘림)
void draw_ending(Shader* shader, int screenW, int screenH);  //--- 화면 맨 위에 CLEAR 글자, 시간
