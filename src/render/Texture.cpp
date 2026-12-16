#include "render/Texture.hpp"

#include "render/GL.hpp"

namespace rb {

Texture::~Texture() {
    reset();
}

Texture::Texture(Texture&& other) noexcept : id_(other.id_), width_(other.width_), height_(other.height_) {
    other.id_ = 0;
    other.width_ = 0;
    other.height_ = 0;
}

Texture& Texture::operator=(Texture&& other) noexcept {
    if (this != &other) {
        reset();
        id_ = other.id_;
        width_ = other.width_;
        height_ = other.height_;
        other.id_ = 0;
        other.width_ = 0;
        other.height_ = 0;
    }
    return *this;
}

void Texture::reset() noexcept {
    if (id_ != 0) {
        if (gl::fn.DeleteTextures) {
            const gl::GLuint id = static_cast<gl::GLuint>(id_);
            gl::fn.DeleteTextures(1, &id);
        }
        id_ = 0;
        width_ = 0;
        height_ = 0;
    }
}

} // namespace rb
