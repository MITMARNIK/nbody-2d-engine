// gui/particle_renderer.hpp
#pragma once

#include <vector>
#include "data/particle_system.hpp"
#include "pdes/pdes_types.hpp"
#include "gl_loader.hpp"

namespace nbody::gui {

struct Camera2D {
    float center_x = 0.0f;
    float center_y = 0.0f;
    float half_extent = 3.2f; // World units from center to vertical edge
};

struct RenderOptions {
    float point_size = 7.0f;
    bool additive_glow = true;
    bool color_by_speed = true;
    bool show_grid = true;
    bool show_lp_overlay = true;
};

// Randare GPU accelerata OpenGL 3.3 Core cu GLSL Shaders pentru particule si grila 2D.
class ParticleRenderer {
public:
    ParticleRenderer() = default;
    ~ParticleRenderer();

    ParticleRenderer(const ParticleRenderer &) = delete;
    ParticleRenderer &operator=(const ParticleRenderer &) = delete;

    bool init();
    void shutdown();

    void render(const ParticleSystem &ps,
                const Camera2D &camera,
                const RenderOptions &opts,
                int viewport_x, int viewport_y,
                int viewport_w, int viewport_h,
                const std::vector<pdes::LPVisualState> *lp_states = nullptr);

private:
    struct ParticleVertex {
        float x;
        float y;
        float speed_norm;
    };

    struct LineVertex {
        float x;
        float y;
    };

    GLuint compile_shader(GLenum type, const char *src);
    GLuint link_program(const char *vert_src, const char *frag_src);
    void build_grid_vertices(const Camera2D &camera, float aspect);

    gl::Functions gl_{};
    bool initialized_ = false;

    // Particle shader & buffers
    GLuint particle_program_ = 0;
    GLuint particle_vao_ = 0;
    GLuint particle_vbo_ = 0;
    std::size_t vbo_capacity_ = 0;
    std::vector<ParticleVertex> vertex_scratch_;

    GLint u_cam_center_ = -1;
    GLint u_cam_scale_ = -1;
    GLint u_point_size_ = -1;
    GLint u_color_by_speed_ = -1;

    // Grid / Overlay shader & buffers
    GLuint line_program_ = 0;
    GLuint line_vao_ = 0;
    GLuint line_vbo_ = 0;
    std::vector<LineVertex> line_scratch_;

    GLint u_line_cam_center_ = -1;
    GLint u_line_cam_scale_ = -1;
    GLint u_line_color_ = -1;
};

} // namespace nbody::gui
