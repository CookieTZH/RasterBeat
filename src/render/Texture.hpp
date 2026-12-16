#pragma once

// RAII handle for an OpenGL texture owned by a Renderer.
//
// Move-only. Texture is an opaque handle: create it with
// Renderer::loadTexture()/loadTextureFromMemory()/blurTexture(), draw it with
// Renderer::drawImage(), and let it go out of scope (or call reset()) to release
// the GPU object. A default-constructed / reset Texture is invalid; drawing an
// invalid texture automatically falls back to the Fluent gradient placeholder.
//
// Lifetime rule: destroy/release textures before Renderer::shutdown(). If the
// renderer has already been shut down, Texture's destructor becomes a no-op
// (the GL context is gone), so a late destructor can never crash.

#include <cstdint>

namespace rb {

class Renderer;

class Texture {
public:
    Texture() = default;
    ~Texture();
    Texture(const Texture&) = delete;
    Texture& operator=(const Texture&) = delete;
    Texture(Texture&& other) noexcept;
    Texture& operator=(Texture&& other) noexcept;

    [[nodiscard]] bool valid() const noexcept { return id_ != 0; }
    [[nodiscard]] int width() const noexcept { return width_; }
    [[nodiscard]] int height() const noexcept { return height_; }

    // Release the GPU texture immediately (safe to call multiple times).
    void reset() noexcept;

private:
    friend class Renderer;
    unsigned int id_ = 0;
    int width_ = 0;
    int height_ = 0;
};

} // namespace rb
