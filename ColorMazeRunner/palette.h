#pragma once

#include <gl/glm/glm.hpp>

class Shader;
struct GLFWwindow;

//--- 원형 물감 팔레트
//--- F를 누르고 있는 동안 화면 가운데에 색 바퀴가 뜨고, 마우스 휠(앞/뒤)로 색을 고른다.
//--- 고른 색은 get_paint_color()로 가져가서 총알(물감) 색으로 쓰면 된다.

void init_palette();                                  //--- 메시 만들기 (init_gun 다음에 호출)
void update_palette(GLFWwindow* window, float dt);    //--- F 키 상태 확인, 열림 애니메이션
void palette_on_scroll(double yoffset);               //--- 마우스 휠 콜백에서 호출
void palette_on_mouse_move(double dx, double dy);     //--- F를 누른 채 마우스를 움직인 양 (마우스 콜백에서 호출)
void draw_palette(Shader* shader, int screenW, int screenH);  //--- 화면에 팔레트 그리기 (조준선 다음)

glm::vec3 get_paint_color();   //--- 지금 고른 물감 색
int get_paint_index();         //--- 지금 고른 색 번호 (0 ~ PALETTE_COLOR_COUNT-1)
bool is_palette_open();        //--- 팔레트가 열려 있는지 (열려 있을 때 발사를 막고 싶으면 사용)

bool is_palette_open();

glm::vec3 get_palette_color(int index);

int get_complementary_index(int index);

int get_palette_color_count();