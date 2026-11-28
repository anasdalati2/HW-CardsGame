#include "Mesh3D.h"

#include <cmath>
#include <glm/gtc/constants.hpp>

using namespace glm;
using std::vector;

Mesh3D::Mesh3D(const vector<float>& data, GLenum mode) : mode(mode)
{
	vertexCount = static_cast<GLsizei>(data.size() / 8);

	glGenVertexArrays(1, &VAO);
	glGenBuffers(1, &VBO);
	glBindVertexArray(VAO);
	glBindBuffer(GL_ARRAY_BUFFER, VBO);
	glBufferData(GL_ARRAY_BUFFER, data.size() * sizeof(float), data.data(), GL_STATIC_DRAW);

	const GLsizei stride = 8 * sizeof(float);
	glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, stride, (void*)0);
	glEnableVertexAttribArray(0);
	glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, stride, (void*)(3 * sizeof(float)));
	glEnableVertexAttribArray(1);
	glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, stride, (void*)(6 * sizeof(float)));
	glEnableVertexAttribArray(2);
	glBindVertexArray(0);
}

Mesh3D::~Mesh3D()
{
	glDeleteBuffers(1, &VBO);
	glDeleteVertexArrays(1, &VAO);
}

void Mesh3D::draw(Shader& shader, const mat4& model) const
{
	shader.setMat4("model", model);
	glBindVertexArray(VAO);
	glDrawArrays(mode, 0, vertexCount);
	glBindVertexArray(0);
}

static void pushVertex(vector<float>& out, vec3 p, vec3 n, vec2 uv)
{
	out.insert(out.end(), { p.x, p.y, p.z, n.x, n.y, n.z, uv.x, uv.y });
}

static void pushQuad(vector<float>& out, vec3 a, vec3 b, vec3 c, vec3 d, vec3 n,
	vec2 ta, vec2 tb, vec2 tc, vec2 td)
{
	pushVertex(out, a, n, ta); pushVertex(out, b, n, tb); pushVertex(out, c, n, tc);
	pushVertex(out, a, n, ta); pushVertex(out, c, n, tc); pushVertex(out, d, n, td);
}

vector<float> Mesh3D::box(vec3 size, float uvPerUnit)
{
	vector<float> v;
	const vec3 h = size * 0.5f;
	auto uvr = [&](float w, float hgt) { return uvPerUnit > 0.0f ? vec2(w * uvPerUnit, hgt * uvPerUnit) : vec2(1.0f); };

	vec2 r;
	r = uvr(size.x, size.z);
	pushQuad(v, { -h.x, h.y, h.z }, { h.x, h.y, h.z }, { h.x, h.y, -h.z }, { -h.x, h.y, -h.z }, { 0, 1, 0 },
		{ 0, 0 }, { r.x, 0 }, { r.x, r.y }, { 0, r.y });
	pushQuad(v, { -h.x, -h.y, -h.z }, { h.x, -h.y, -h.z }, { h.x, -h.y, h.z }, { -h.x, -h.y, h.z }, { 0, -1, 0 },
		{ 0, 0 }, { r.x, 0 }, { r.x, r.y }, { 0, r.y });
	r = uvr(size.x, size.y);
	pushQuad(v, { -h.x, -h.y, h.z }, { h.x, -h.y, h.z }, { h.x, h.y, h.z }, { -h.x, h.y, h.z }, { 0, 0, 1 },
		{ 0, 0 }, { r.x, 0 }, { r.x, r.y }, { 0, r.y });
	pushQuad(v, { h.x, -h.y, -h.z }, { -h.x, -h.y, -h.z }, { -h.x, h.y, -h.z }, { h.x, h.y, -h.z }, { 0, 0, -1 },
		{ 0, 0 }, { r.x, 0 }, { r.x, r.y }, { 0, r.y });
	r = uvr(size.z, size.y);
	pushQuad(v, { h.x, -h.y, h.z }, { h.x, -h.y, -h.z }, { h.x, h.y, -h.z }, { h.x, h.y, h.z }, { 1, 0, 0 },
		{ 0, 0 }, { r.x, 0 }, { r.x, r.y }, { 0, r.y });
	pushQuad(v, { -h.x, -h.y, -h.z }, { -h.x, -h.y, h.z }, { -h.x, h.y, h.z }, { -h.x, h.y, -h.z }, { -1, 0, 0 },
		{ 0, 0 }, { r.x, 0 }, { r.x, r.y }, { 0, r.y });
	return v;
}

vector<float> Mesh3D::lathe(const vector<vec2>& profile, int segments)
{
	vector<float> v;
	const int n = static_cast<int>(profile.size());
	if (n < 2 || segments < 3) return v;

	vector<vec2> normals2D(n);
	for (int j = 0; j < n; j++) {
		vec2 prev = profile[std::max(j - 1, 0)];
		vec2 next = profile[std::min(j + 1, n - 1)];
		vec2 cur = profile[j];
		vec2 t;
		if (j > 0 && length(cur - prev) < 1e-6f)      t = next - cur;
		else if (j < n - 1 && length(next - cur) < 1e-6f) t = cur - prev;
		else                                           t = next - prev;
		vec2 nn(t.y, -t.x);
		normals2D[j] = length(nn) > 1e-8f ? normalize(nn) : vec2(0, 1);
	}

	const float twoPi = glm::two_pi<float>();
	for (int i = 0; i < segments; i++) {
		float a0 = twoPi * i / segments, a1 = twoPi * (i + 1) / segments;
		float u0 = float(i) / segments, u1 = float(i + 1) / segments;
		for (int j = 0; j < n - 1; j++) {
			vec2 p0 = profile[j], p1 = profile[j + 1];
			if (length(p1 - p0) < 1e-6f) continue;
			vec2 n0 = normals2D[j], n1 = normals2D[j + 1];
			float v0 = float(j) / (n - 1), v1 = float(j + 1) / (n - 1);

			auto P = [](vec2 p, float a) { return vec3(p.x * cos(a), p.y, p.x * sin(a)); };
			auto N = [](vec2 nn, float a) { return normalize(vec3(nn.x * cos(a), nn.y, nn.x * sin(a))); };

			pushVertex(v, P(p0, a0), N(n0, a0), { u0, v0 });
			pushVertex(v, P(p1, a1), N(n1, a1), { u1, v1 });
			pushVertex(v, P(p0, a1), N(n0, a1), { u1, v0 });

			pushVertex(v, P(p0, a0), N(n0, a0), { u0, v0 });
			pushVertex(v, P(p1, a0), N(n1, a0), { u0, v1 });
			pushVertex(v, P(p1, a1), N(n1, a1), { u1, v1 });
		}
	}
	return v;
}

vector<float> Mesh3D::sphere(float radius, int segments, int rings)
{
	vector<vec2> profile;
	for (int k = 0; k <= rings; k++) {
		float t = glm::pi<float>() * k / rings;
		profile.push_back({ radius * sin(t), -radius * cos(t) });
	}
	return lathe(profile, segments);
}

vector<float> Mesh3D::cylinder(float radius, float height, int segments)
{
	return lathe({ {0, 0}, {radius, 0}, {radius, 0}, {radius, height}, {radius, height}, {0, height} }, segments);
}

vector<float> Mesh3D::torus(float R, float r, int majorSeg, int minorSeg)
{
	vector<float> v;
	const float twoPi = glm::two_pi<float>();
	auto point = [&](int i, int j, vec3& p, vec3& n) {
		float a = twoPi * i / majorSeg, b = twoPi * j / minorSeg;
		vec3 centre(R * cos(a), 0.0f, R * sin(a));
		n = vec3(cos(b) * cos(a), sin(b), cos(b) * sin(a));
		p = centre + r * n;
	};
	for (int i = 0; i < majorSeg; i++)
		for (int j = 0; j < minorSeg; j++) {
			vec3 p00, n00, p10, n10, p11, n11, p01, n01;
			point(i, j, p00, n00); point(i + 1, j, p10, n10);
			point(i + 1, j + 1, p11, n11); point(i, j + 1, p01, n01);
			vec2 t00(float(i) / majorSeg, float(j) / minorSeg), t11(float(i + 1) / majorSeg, float(j + 1) / minorSeg);
			pushVertex(v, p00, n00, t00); pushVertex(v, p10, n10, { t11.x, t00.y }); pushVertex(v, p11, n11, t11);
			pushVertex(v, p00, n00, t00); pushVertex(v, p11, n11, t11); pushVertex(v, p01, n01, { t00.x, t11.y });
		}
	return v;
}
