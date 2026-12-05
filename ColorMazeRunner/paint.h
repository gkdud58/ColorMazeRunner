#pragma once


#include <gl/glm/glm.hpp>

class Shader;

void init_decals();

void spawn_decal(const glm::vec3& pos, const glm::vec3& normal, const glm::vec3& color);

void draw_decals(Shader* shader);