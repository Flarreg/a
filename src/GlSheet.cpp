#include "GlSheet.hpp"

#include <bit>

#ifdef SHARP_TEST
    #define GL_GLEXT_PROTOTYPES
    #include <GL/gl.h>
    #include <GL/glext.h>
#else
    #include <Geode/Geode.hpp>
#endif

namespace {
    GLint param(GLenum name) {
        GLint value = 0;
        glGetTexParameteriv(GL_TEXTURE_2D, name, &value);
        return value;
    }

    void put(GLint level, sharp::gl::Level const& image) {
        glTexImage2D(
            GL_TEXTURE_2D, level, GL_RGBA8, image.width, image.height, 0,
            GL_RGBA, GL_UNSIGNED_BYTE, image.rgba
        );
    }

    void clearErrors() {
        for (int i = 0; i < 16 && glGetError() != GL_NO_ERROR; ++i) {}
    }
}

int sharp::gl::currentScale(int originalWidth) {
    GLint width = 0;
    glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &width);
    return originalWidth > 0 && width > originalWidth ? width / originalWidth : 1;
}

bool sharp::gl::upload(std::span<Level const> levels, bool original) {
    if (levels.empty()) return false;
    GLint alignment = 4;
    glGetIntegerv(GL_UNPACK_ALIGNMENT, &alignment);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    clearErrors();

    GLint const last = static_cast<GLint>(levels.size()) - 1;
    for (GLint i = 0; i <= last; ++i) put(i, levels[i]);
    bool const ok = glGetError() == GL_NO_ERROR;

    if (ok) {
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, last);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_BASE_LEVEL, original ? last : 0);
        if (last > 0) {
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
            // Lean toward the sharp level when an object falls between two.
            glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_LOD_BIAS, -0.5f);
        }
    }
    else {
        for (GLint i = 1; i <= last; ++i) put(i, { nullptr, 0, 0 });
        put(0, levels.back());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_BASE_LEVEL, 0);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
        clearErrors();
    }
    glPixelStorei(GL_UNPACK_ALIGNMENT, alignment);
    return ok;
}

void sharp::gl::showOriginal(int scale, bool original) {
    int const last = std::countr_zero(static_cast<unsigned>(scale));
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_BASE_LEVEL, original ? last : 0);
}

bool sharp::gl::isPixelArtFiltered() {
    return param(GL_TEXTURE_MAG_FILTER) == GL_NEAREST;
}

bool sharp::gl::repeatsX() {
    return param(GL_TEXTURE_WRAP_S) == GL_REPEAT;
}

bool sharp::gl::repeatsY() {
    return param(GL_TEXTURE_WRAP_T) == GL_REPEAT;
}

int sharp::gl::maxSize() {
    GLint size = 0;
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &size);
    return size;
}
