#pragma once

class Shader;
class Camera;
struct GLFWwindow;

//--- 물감 총알: 좌클릭을 누르고 있으면 총열이 돌다가 작은 물감 공이 연사로 나간다.
//--- 총알 색은 F 팔레트에서 고른 색. 벽/바닥에 닿거나 시간이 지나면 사라진다.

void init_bullets();                                          //--- 공 메시 만들기 (init_gun 다음)
void update_bullets(GLFWwindow* window, const Camera* camera, float dt);  //--- 발사 + 이동 + 충돌 (update_gun 다음)
void draw_bullets(Shader* shader);                            //--- 월드에 총알 그리기 (draw_gun 전에)
int bullet_count();                                           //--- 지금 날아가는 총알 개수 (디버그용)
