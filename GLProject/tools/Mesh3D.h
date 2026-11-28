#pragma once
#ifndef MESH3D_H
#define MESH3D_H

#include <vector>
#include <glm/glm.hpp>
#include <learnopengl/shader_m.h>

class Mesh3D {
public:
	explicit Mesh3D(const std::vector<float>& interleaved, GLenum mode = GL_TRIANGLES);
	~Mesh3D();

	Mesh3D(const Mesh3D&) = delete;
	Mesh3D& operator=(const Mesh3D&) = delete;

	void draw(Shader& shader, const glm::mat4& model) const;

	static std::vector<float> box(glm::vec3 size, float uvPerUnit = 0.0f);

	static std::vector<float> lathe(const std::vector<glm::vec2>& profile, int segments);

	static std::vector<float> sphere(float radius, int segments, int rings);
	static std::vector<float> cylinder(float radius, float height, int segments);
	static std::vector<float> torus(float majorRadius, float minorRadius, int majorSeg, int minorSeg);

private:
	GLuint VAO = 0;
	GLuint VBO = 0;
	GLsizei vertexCount = 0;
	GLenum mode = GL_TRIANGLES;
};

#endif
