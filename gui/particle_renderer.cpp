// gui/particle_renderer.cpp
#include "particle_renderer.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>

namespace nbody::gui {

namespace {

const char *kParticleVertSrc = R"GLSL(
#version 330 core
layout (location = 0) in vec2 aPos;
layout (location = 1) in float aSpeed;

uniform vec2 uCamCenter;
uniform vec2 uCamScale;
uniform float uPointSize;

out float vSpeed;

void main() {
    vec2 ndc = (aPos - uCamCenter) * uCamScale;
    gl_Position = vec4(ndc, 0.0, 1.0);
    gl_PointSize = uPointSize;
    vSpeed = aSpeed;
}
)GLSL";

const char *kParticleFragSrc = R"GLSL(
#version 330 core
in float vSpeed;
out vec4 FragColor;

uniform float uColorBySpeed;

vec3 speedPalette(float t) {
    // Deep space cyan -> bright electric blue -> warm gold -> hot coral
    vec3 c0 = vec3(0.22, 0.62, 1.00);
    vec3 c1 = vec3(0.45, 0.90, 1.00);
    vec3 c2 = vec3(1.00, 0.86, 0.42);
    vec3 c3 = vec3(1.00, 0.42, 0.25);

    if (t < 0.35) {
        return mix(c0, c1, t / 0.35);
    } else if (t < 0.72) {
        return mix(c1, c2, (t - 0.35) / 0.37);
    } else {
        return mix(c2, c3, clamp((t - 0.72) / 0.28, 0.0, 1.0));
    }
}

void main() {
    vec2 p = gl_PointCoord * 2.0 - 1.0;
    float r2 = dot(p, p);
    if (r2 > 1.0) {
        discard;
    }
    float core = exp(-r2 * 5.2);
    float halo = exp(-r2 * 1.8) * 0.38;
    float alpha = clamp(core + halo, 0.0, 1.0);

    vec3 baseColor = (uColorBySpeed > 0.5)
        ? speedPalette(clamp(vSpeed, 0.0, 1.0))
        : vec3(0.45, 0.82, 1.0);

    vec3 finalColor = mix(baseColor, vec3(1.0, 1.0, 1.0), core * 0.45);
    FragColor = vec4(finalColor, alpha);
}
)GLSL";

const char *kLineVertSrc = R"GLSL(
#version 330 core
layout (location = 0) in vec2 aPos;

uniform vec2 uCamCenter;
uniform vec2 uCamScale;

void main() {
    vec2 ndc = (aPos - uCamCenter) * uCamScale;
    gl_Position = vec4(ndc, 0.0, 1.0);
}
)GLSL";

const char *kLineFragSrc = R"GLSL(
#version 330 core
uniform vec4 uColor;
out vec4 FragColor;

void main() {
    FragColor = uColor;
}
)GLSL";

} // namespace

ParticleRenderer::~ParticleRenderer() {
    shutdown();
}

GLuint ParticleRenderer::compile_shader(GLenum type, const char *src) {
    GLuint shader = gl_.CreateShader(type);
    gl_.ShaderSource(shader, 1, &src, nullptr);
    gl_.CompileShader(shader);

    GLint ok = 0;
    gl_.GetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[512];
        gl_.GetShaderInfoLog(shader, sizeof(log), nullptr, log);
        std::cerr << "[OpenGL Shader Error] " << log << "\n";
        gl_.DeleteShader(shader);
        return 0;
    }
    return shader;
}

GLuint ParticleRenderer::link_program(const char *vert_src, const char *frag_src) {
    GLuint vs = compile_shader(GL_VERTEX_SHADER, vert_src);
    GLuint fs = compile_shader(GL_FRAGMENT_SHADER, frag_src);
    if (!vs || !fs) {
        if (vs) gl_.DeleteShader(vs);
        if (fs) gl_.DeleteShader(fs);
        return 0;
    }

    GLuint prog = gl_.CreateProgram();
    gl_.AttachShader(prog, vs);
    gl_.AttachShader(prog, fs);
    gl_.LinkProgram(prog);

    gl_.DeleteShader(vs);
    gl_.DeleteShader(fs);

    GLint ok = 0;
    gl_.GetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[512];
        gl_.GetProgramInfoLog(prog, sizeof(log), nullptr, log);
        std::cerr << "[OpenGL Link Error] " << log << "\n";
        gl_.DeleteProgram(prog);
        return 0;
    }
    return prog;
}

bool ParticleRenderer::init() {
    if (!gl_.load()) {
        std::cerr << "[OpenGL] Failed to load OpenGL 3.3 Core functions.\n";
        return false;
    }

    particle_program_ = link_program(kParticleVertSrc, kParticleFragSrc);
    line_program_ = link_program(kLineVertSrc, kLineFragSrc);
    if (!particle_program_ || !line_program_) {
        return false;
    }

    u_cam_center_ = gl_.GetUniformLocation(particle_program_, "uCamCenter");
    u_cam_scale_ = gl_.GetUniformLocation(particle_program_, "uCamScale");
    u_point_size_ = gl_.GetUniformLocation(particle_program_, "uPointSize");
    u_color_by_speed_ = gl_.GetUniformLocation(particle_program_, "uColorBySpeed");

    u_line_cam_center_ = gl_.GetUniformLocation(line_program_, "uCamCenter");
    u_line_cam_scale_ = gl_.GetUniformLocation(line_program_, "uCamScale");
    u_line_color_ = gl_.GetUniformLocation(line_program_, "uColor");

    // Particle VAO/VBO
    gl_.GenVertexArrays(1, &particle_vao_);
    gl_.GenBuffers(1, &particle_vbo_);
    gl_.BindVertexArray(particle_vao_);
    gl_.BindBuffer(GL_ARRAY_BUFFER, particle_vbo_);
    gl_.EnableVertexAttribArray(0);
    gl_.VertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(ParticleVertex), reinterpret_cast<const void *>(0));
    gl_.EnableVertexAttribArray(1);
    gl_.VertexAttribPointer(1, 1, GL_FLOAT, GL_FALSE, sizeof(ParticleVertex),
                            reinterpret_cast<const void *>(offsetof(ParticleVertex, speed_norm)));
    gl_.BindVertexArray(0);

    // Line VAO/VBO
    gl_.GenVertexArrays(1, &line_vao_);
    gl_.GenBuffers(1, &line_vbo_);
    gl_.BindVertexArray(line_vao_);
    gl_.BindBuffer(GL_ARRAY_BUFFER, line_vbo_);
    gl_.EnableVertexAttribArray(0);
    gl_.VertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(LineVertex), reinterpret_cast<const void *>(0));
    gl_.BindVertexArray(0);

    initialized_ = true;
    return true;
}

void ParticleRenderer::shutdown() {
    if (!initialized_) return;
    if (particle_vbo_) gl_.DeleteBuffers(1, &particle_vbo_);
    if (particle_vao_) gl_.DeleteVertexArrays(1, &particle_vao_);
    if (particle_program_) gl_.DeleteProgram(particle_program_);
    if (line_vbo_) gl_.DeleteBuffers(1, &line_vbo_);
    if (line_vao_) gl_.DeleteVertexArrays(1, &line_vao_);
    if (line_program_) gl_.DeleteProgram(line_program_);
    particle_vbo_ = particle_vao_ = particle_program_ = 0;
    line_vbo_ = line_vao_ = line_program_ = 0;
    initialized_ = false;
}

void ParticleRenderer::build_grid_vertices(const Camera2D &camera, float aspect) {
    line_scratch_.clear();
    const float half_h = camera.half_extent;
    const float half_w = camera.half_extent * aspect;

    // Choose a clean power-of-10 grid spacing
    float step = 1.0f;
    const float target = half_h * 0.45f;
    while (step * 2.0f < target) step *= 2.0f;
    while (step * 0.5f > target && step > 0.05f) step *= 0.5f;

    const float min_x = std::floor((camera.center_x - half_w) / step) * step;
    const float max_x = std::ceil((camera.center_x + half_w) / step) * step;
    const float min_y = std::floor((camera.center_y - half_h) / step) * step;
    const float max_y = std::ceil((camera.center_y + half_h) / step) * step;

    for (float x = min_x; x <= max_x + 0.0001f; x += step) {
        line_scratch_.push_back({x, min_y});
        line_scratch_.push_back({x, max_y});
    }
    for (float y = min_y; y <= max_y + 0.0001f; y += step) {
        line_scratch_.push_back({min_x, y});
        line_scratch_.push_back({max_x, y});
    }
}

void ParticleRenderer::render(const ParticleSystem &ps,
                              const Camera2D &camera,
                              const RenderOptions &opts,
                              int viewport_x, int viewport_y,
                              int viewport_w, int viewport_h,
                              const std::vector<pdes::LPVisualState> *lp_states) {
    if (!initialized_ || viewport_w <= 0 || viewport_h <= 0) return;

    glViewport(viewport_x, viewport_y, viewport_w, viewport_h);

    const float aspect = static_cast<float>(viewport_w) / static_cast<float>(viewport_h);
    const float scale_y = 1.0f / std::max(camera.half_extent, 1e-4f);
    const float scale_x = scale_y / aspect;

    glEnable(GL_BLEND);

    // 1. Optional subtle coordinate grid
    if (opts.show_grid) {
        build_grid_vertices(camera, aspect);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        gl_.UseProgram(line_program_);
        gl_.Uniform2f(u_line_cam_center_, camera.center_x, camera.center_y);
        gl_.Uniform2f(u_line_cam_scale_, scale_x, scale_y);
        gl_.Uniform4f(u_line_color_, 0.25f, 0.34f, 0.48f, 0.22f);

        gl_.BindVertexArray(line_vao_);
        gl_.BindBuffer(GL_ARRAY_BUFFER, line_vbo_);
        gl_.BufferData(GL_ARRAY_BUFFER,
                       static_cast<GLsizeiptr>(line_scratch_.size() * sizeof(LineVertex)),
                       line_scratch_.data(), GL_STREAM_DRAW);
        glDrawArrays(GL_LINES, 0, static_cast<GLsizei>(line_scratch_.size()));
        gl_.BindVertexArray(0);
    }

    // 2. Particles
    const std::size_t n = ps.size();
    if (n == 0) return;

    vertex_scratch_.resize(n);
    double max_v2 = 1e-9;
    if (opts.color_by_speed) {
        for (std::size_t i = 0; i < n; ++i) {
            const double v2 = ps.vx[i] * ps.vx[i] + ps.vy[i] * ps.vy[i];
            if (v2 > max_v2) max_v2 = v2;
        }
    }
    const double inv_max_v = 1.0 / std::sqrt(max_v2);

    for (std::size_t i = 0; i < n; ++i) {
        const double v = opts.color_by_speed
            ? std::sqrt(ps.vx[i] * ps.vx[i] + ps.vy[i] * ps.vy[i]) * inv_max_v
            : 0.3;
        vertex_scratch_[i] = {
            static_cast<float>(ps.x[i]),
            static_cast<float>(ps.y[i]),
            static_cast<float>(std::clamp(v, 0.0, 1.0))
        };
    }

    glEnable(GL_PROGRAM_POINT_SIZE);
    if (opts.additive_glow) {
        glBlendFunc(GL_SRC_ALPHA, GL_ONE);
    } else {
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    }

    gl_.UseProgram(particle_program_);
    gl_.Uniform2f(u_cam_center_, camera.center_x, camera.center_y);
    gl_.Uniform2f(u_cam_scale_, scale_x, scale_y);
    gl_.Uniform1f(u_point_size_, opts.point_size);
    gl_.Uniform1f(u_color_by_speed_, opts.color_by_speed ? 1.0f : 0.0f);

    gl_.BindVertexArray(particle_vao_);
    gl_.BindBuffer(GL_ARRAY_BUFFER, particle_vbo_);
    if (n > vbo_capacity_) {
        vbo_capacity_ = n;
        gl_.BufferData(GL_ARRAY_BUFFER,
                       static_cast<GLsizeiptr>(vbo_capacity_ * sizeof(ParticleVertex)),
                       vertex_scratch_.data(), GL_STREAM_DRAW);
    } else {
        gl_.BufferSubData(GL_ARRAY_BUFFER, 0,
                          static_cast<GLsizeiptr>(n * sizeof(ParticleVertex)),
                          vertex_scratch_.data());
    }

    glDrawArrays(GL_POINTS, 0, static_cast<GLsizei>(n));
    gl_.BindVertexArray(0);

    // 3. Optional PDES Logical Process (LP) Spatial Partition Overlay
    if (opts.show_lp_overlay && lp_states != nullptr && !lp_states->empty()) {
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        gl_.UseProgram(line_program_);
        gl_.Uniform2f(u_line_cam_center_, camera.center_x, camera.center_y);
        gl_.Uniform2f(u_line_cam_scale_, scale_x, scale_y);
        gl_.BindVertexArray(line_vao_);
        gl_.BindBuffer(GL_ARRAY_BUFFER, line_vbo_);

        for (const auto &lp : *lp_states) {
            if (lp.had_rollback_recently) {
                gl_.Uniform4f(u_line_color_, 1.0f, 0.30f, 0.25f, 0.85f); // Coral-red: Rollback
            } else if (lp.was_waiting) {
                gl_.Uniform4f(u_line_color_, 1.0f, 0.72f, 0.20f, 0.65f); // Amber: Blocked/Throttled
            } else {
                gl_.Uniform4f(u_line_color_, 0.25f, 0.85f, 1.0f, 0.55f); // Cyan: Active LP
            }

            const LineVertex rect[8] = {
                {lp.min_x, lp.min_y}, {lp.max_x, lp.min_y},
                {lp.max_x, lp.min_y}, {lp.max_x, lp.max_y},
                {lp.max_x, lp.max_y}, {lp.min_x, lp.max_y},
                {lp.min_x, lp.max_y}, {lp.min_x, lp.min_y}
            };
            gl_.BufferData(GL_ARRAY_BUFFER, sizeof(rect), rect, GL_STREAM_DRAW);
            glDrawArrays(GL_LINES, 0, 8);
        }
        gl_.BindVertexArray(0);
    }

    gl_.UseProgram(0);
}

} // namespace nbody::gui
