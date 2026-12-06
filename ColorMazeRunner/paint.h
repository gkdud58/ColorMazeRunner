#pragma once


#include <gl/glm/glm.hpp>

class Shader;

void init_decals();

void spawn_decal(const glm::vec3& pos, const glm::vec3& normal, const glm::vec3& color);

void draw_decals(Shader* shader);

//--- 상자(가운데, 반 크기) 안에 묻은 물감 지우기 (C4로 벽이 부서졌을 때)
void remove_decals_in_box(const glm::vec3& center, const glm::vec3& half);