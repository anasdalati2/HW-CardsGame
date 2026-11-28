#pragma once
#ifndef POLYGON_H
#define POLYGON_H

#include <vector>
#include <glm/glm.hpp>
#include <learnopengl/shader_m.h>

class PolygonWithTexture {
public:
	PolygonWithTexture(std::vector<glm::vec3> v, std::vector<glm::vec2> t, glm::vec3 c = glm::vec3(1.0f, 1.0f, 1.0f));
	void transformation(glm::mat4 t);
	void setTexture(GLuint& t);
	void draw(Shader& shader);
	void deleteBuffers();

private:
	std::vector<float> vertices;
	glm::vec3 color;
	glm::mat4 model;
	GLuint texture;
	GLuint VAO;
	GLuint VBO;
	PolygonWithTexture();
};

#endif
