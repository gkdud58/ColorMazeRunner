#pragma once

#include <gl/glm/glm.hpp>

class Shader;
struct GLFWwindow;

// 원형 물감 팔레트: F를 누르면 색 바퀴가 뜨고 마우스 휠로 색을 고른다

void init_palette();                                  // init_gun 다음에 호출
void update_palette(GLFWwindow* window, float dt);    // F 키 상태, 열림 애니메이션
void palette_on_scroll(double yoffset);               // 마우스 휠 콜백
void palette_on_mouse_move(double dx, double dy);     // 마우스 콜백
void draw_palette(Shader* shader, int screenW, int screenH);  // 조준선 다음에 그림

glm::vec3 get_paint_color();   // 지금 고른 물감 색
int get_paint_index();         // 지금 고른 색 번호
bool is_palette_open();        // 팔레트가 열려 있는지

bool is_palette_open();

glm::vec3 get_palette_color(int index);

int get_complementary_index(int index);

int get_palette_color_count();