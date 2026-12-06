#pragma once

#include <string>
#include <unordered_map>
#include <GL/glew.h>
#include <gl/glm/glm.hpp>

class Shader {
public:
	GLuint ID;

	Shader(const char* vertexPath, const char* fragmentPath);

	void use() const;
	void setBool(const std::string& name, bool value) const;
	void setInt(const std::string& name, int value) const;
	void setVec2(const std::string& name, const glm::vec2& value) const;
	void setVec3(const std::string& name, const glm::vec3& value) const;
	void setMat4(const std::string& name, const glm::mat4& value) const;

	void setFloat(const std::string& name, float value) const;

private:
	//--- 최적화: glGetUniformLocation은 드라이버에서 이름을 찾는 느린 호출이라, 한 번 찾은 위치는 기억해 두고 다시 씀
	mutable std::unordered_map<std::string, GLint> uniformCache;
	GLint loc(const std::string& name) const;
};
