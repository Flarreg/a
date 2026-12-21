// Runs the texture swap on a real OpenGL driver and looks at the pixels.
#define GL_GLEXT_PROTOTYPES
#include "../src/GlSheet.hpp"
#include "../src/Upscaler.hpp"

#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GL/gl.h>
#include <GL/glext.h>

#include <cmath>
#include <cstdio>
#include <vector>

using Image = std::vector<uint8_t>;
static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL line %d  %s\n", __LINE__, #cond); ++failures; } } while (0)

static bool startGL() {
    auto getDisplay = reinterpret_cast<PFNEGLGETPLATFORMDISPLAYEXTPROC>(eglGetProcAddress("eglGetPlatformDisplayEXT"));
    EGLDisplay d = getDisplay(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, nullptr);
    if (!eglInitialize(d, nullptr, nullptr) || !eglBindAPI(EGL_OPENGL_API)) return false;
    EGLint const attrs[] { EGL_RENDERABLE_TYPE, EGL_OPENGL_BIT, EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_NONE };
    EGLConfig config; EGLint n = 0;
    eglChooseConfig(d, attrs, &config, 1, &n);
    EGLContext c = eglCreateContext(d, n ? config : nullptr, EGL_NO_CONTEXT, nullptr);
    return c && eglMakeCurrent(d, EGL_NO_SURFACE, EGL_NO_SURFACE, c);
}

// A small sheet: sprites with hard edges, packed 2 px apart.
static Image sheet(int w, int h, int s) {
    Image i(static_cast<size_t>(w) * s * h * s * 4, 0);
    int const ss = 8;
    for (int y = 0; y < h * s; ++y) for (int x = 0; x < w * s; ++x) {
        double sum[4] {};
        for (int b = 0; b < ss; ++b) for (int a = 0; a < ss; ++a) {
            double const px = (x + (a + .5) / ss) / s, py = (y + (b + .5) / ss) / s;
            double const lx = std::fmod(px, 32) - 16, ly = std::fmod(py, 32) - 16;
            bool const round = (int(px / 32) + int(py / 32)) % 2;
            bool const in = round ? lx * lx + ly * ly < 13.7 * 13.7 : std::abs(lx) + std::abs(ly) < 14.3;
            bool const core = round ? lx * lx + ly * ly < 9.2 * 9.2 : std::abs(lx) + std::abs(ly) < 9.1;
            if (in) { sum[0] += core ? 40 : 255; sum[1] += core ? 90 : 255; sum[2] += core ? 220 : 255; sum[3] += 255; }
        }
        for (int c = 0; c < 4; ++c) i[(static_cast<size_t>(y) * w * s + x) * 4 + c] = std::lround(sum[c] / (ss * ss));
    }
    return i;
}

// Draws sprite (sx, sy, 64x64) the way the engine does: fractions of the size it believes in.
static Image draw(GLuint tex, int believedW, int believedH, int sx, int sy, int size) {
    GLuint fbo, rb;
    glGenFramebuffers(1, &fbo); glGenRenderbuffers(1, &rb);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo); glBindRenderbuffer(GL_RENDERBUFFER, rb);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, size, size);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, rb);
    glViewport(0, 0, size, size);
    glClearColor(0, 0, 0, 0); glClear(GL_COLOR_BUFFER_BIT);
    glEnable(GL_TEXTURE_2D); glBindTexture(GL_TEXTURE_2D, tex);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
    float const l = float(sx) / believedW, r = float(sx + 64) / believedW, t = float(sy) / believedH, b = float(sy + 64) / believedH;
    glBegin(GL_TRIANGLE_STRIP);
    glTexCoord2f(l, t); glVertex2f(-1, -1); glTexCoord2f(r, t); glVertex2f(1, -1);
    glTexCoord2f(l, b); glVertex2f(-1, 1); glTexCoord2f(r, b); glVertex2f(1, 1);
    glEnd();
    Image o(static_cast<size_t>(size) * size * 4);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, size, size, GL_RGBA, GL_UNSIGNED_BYTE, o.data());
    glDeleteFramebuffers(1, &fbo); glDeleteRenderbuffers(1, &rb);
    return o;
}
static double rms(Image const& a, Image const& b) {
    double s = 0;
    for (size_t i = 0; i < a.size(); ++i) s += (double(a[i]) - b[i]) * (double(a[i]) - b[i]);
    return std::sqrt(s / a.size());
}
static GLuint vanilla(Image const& px, int w, int h) {
    GLuint t; glGenTextures(1, &t); glBindTexture(GL_TEXTURE_2D, t);
    for (GLenum f : { GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER }) glTexParameteri(GL_TEXTURE_2D, f, GL_LINEAR);
    for (GLenum f : { GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T }) glTexParameteri(GL_TEXTURE_2D, f, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
    return t;
}

int main() {
    if (!startGL()) { std::puts("no OpenGL here, skipped"); return 0; }
    std::printf("%s\n", glGetString(GL_RENDERER));
    for (auto [w, h] : { std::pair { 256, 256 }, { 260, 194 } }) {  // the second is not a power of two
        Image const one = sheet(w, h, 1), ideal2 = sheet(w, h, 2), ideal4 = sheet(w, h, 4);
        GLuint const before = vanilla(one, w, h), best = vanilla(ideal4, w * 4, h * 4), t = vanilla(one, w, h);
        Image two(one.size() * 4), four(one.size() * 16);
        sharp::upscale2x(one.data(), w, h, two.data(), { .premultiplied = true });
        sharp::upscale2x(two.data(), w * 2, h * 2, four.data(), { .premultiplied = true });

        for (int scale : { 2, 4 }) {
            glBindTexture(GL_TEXTURE_2D, t);
            std::vector<sharp::gl::Level> levels;
            if (scale == 4) levels.push_back({ four.data(), w * 4, h * 4 });
            levels.push_back({ two.data(), w * 2, h * 2 });
            levels.push_back({ one.data(), w, h });
            CHECK(sharp::gl::upload(levels, false));
            CHECK(sharp::gl::currentScale(w) == scale);

            for (int size : { 108, 256 }) {  // 1.69x is a 4K render, 4x is a scaled-up object
                auto const truth = draw(best, w, h, 64, 64, size);
                double const old = rms(draw(before, w, h, 64, 64, size), truth), now = rms(draw(t, w, h, 64, 64, size), truth);
                std::printf("%dx%d sheet at %dx, drawn %.2fx: error %.2f -> %.2f\n", w, h, scale, size / 64.0, old, now);
                CHECK(now < old * 0.7);
            }
            // Drawn small, it must look like it always did.
            CHECK(rms(draw(t, w, h, 64, 64, 32), draw(before, w, h, 64, 64, 32)) < 6);
            // Compare key: identical to the untouched game, then back again.
            glBindTexture(GL_TEXTURE_2D, t); sharp::gl::showOriginal(scale, true);
            CHECK(rms(draw(t, w, h, 64, 64, 108), draw(before, w, h, 64, 64, 108)) < 0.01);
            CHECK(sharp::gl::currentScale(w) == scale);
            glBindTexture(GL_TEXTURE_2D, t); sharp::gl::showOriginal(scale, false);
            CHECK(rms(draw(t, w, h, 64, 64, 108), draw(before, w, h, 64, 64, 108)) > 1);
        }
        // The game reloads the file into the same texture: noticed as not sharpened.
        GLuint const again = vanilla(one, w, h);
        CHECK(sharp::gl::currentScale(w) == 1);
        glDeleteTextures(1, &again);

        // A size the GPU refuses: falls back to exactly the original.
        GLuint const refused = vanilla(one, w, h);
        int const huge = sharp::gl::maxSize() * 2;
        CHECK(!sharp::gl::upload(std::vector<sharp::gl::Level> { { nullptr, huge, huge }, { one.data(), w, h } }, false));
        CHECK(rms(draw(refused, w, h, 64, 64, 108), draw(before, w, h, 64, 64, 108)) < 0.01);
        CHECK(glGetError() == GL_NO_ERROR);
    }
    std::puts(failures ? "FAILED" : "all passed");
    return failures != 0;
}
