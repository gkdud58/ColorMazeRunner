#pragma once

#include <gl/glm/glm.hpp>

class Shader;
class Camera;

void init_scope();

typedef void (*SceneDrawFn)(const glm::mat4& view, const glm::mat4& projection);
void draw_scopelens(SceneDrawFn drawScene, const Camera* camera, int screenW, int screenH, float aimAmount);