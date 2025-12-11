/* SPDX-FileCopyrightText: 2005 Blender Authors
 *
 * SPDX-License-Identifier: GPL-2.0-or-later */

/** \file
 * \ingroup gpu
 *
 * A `gpu::TextureFromPool` is a wrapper around backend specific texture objects whose usage is
 * transient and can be shared between parts of an engine or across several parts of blender.
 */

#pragma once

#include "BLI_vector.hh"

#include "GPU_texture.hh"

/* Texture pool resources have one of two lifetimes. Transient resources must be handed back in
 * the same cycle. Persistent resources must not, but will be invalidated on full reset. */
enum eGPUTextureLifetime { GPU_TEXTURE_LIFETIME_TRANSIENT, GPU_TEXTURE_LIFETIME_PERSISTENT };

namespace blender::gpu {

struct TexturePool {
  virtual ~TexturePool() = default;

  /* Return the texture pool from the active GPUContext.
   * Only valid if a context is active. */
  static TexturePool &get();

  /* Acquire a texture from the pool with the given characteristics. */
  virtual Texture *acquire_texture(int width,
                                   int height,
                                   TextureFormat format,
                                   eGPUTextureUsage usage = GPU_TEXTURE_USAGE_GENERAL,
                                   eGPUTextureLifetime lifetime = GPU_TEXTURE_LIFETIME_TRANSIENT) = 0;

  /* Release the texture so that its memory can be reused at some other point. */
  virtual void release_texture(Texture *tmp_tex) = 0;

  /* Switch lifetime of a texture from/to transient to/form persistent. */
  virtual void make_texture_persistent(Texture *tex) = 0;
  virtual void make_texture_transient(Texture *tex) = 0;

  /* Query whether a texture is resident with specific lifetime. */
  virtual bool is_texture_persistent(Texture *tex) const = 0;
  virtual bool is_texture_transient(Texture *tex) const = 0;

  /* Ensure no texture is still acquired and release unused textures.
   * If `force_free` is true, free all the texture memory inside the pool.
   * Otherwise, only unused textures will be freed. */
  virtual void reset(bool force_free = false) = 0;
};

/**
 * Old texture pool implementation, to be used while a backend-specific
 * implementation is not yet available.
 */
class TexturePoolImpl : public TexturePool {
  /* Defer deallocation enough cycles to avoid interleaved calls to different viewport render
   * functions (selection / display) causing constant allocation / deallocation (See #113024). */
  static constexpr int max_unused_cycles_ = 8;

  struct TextureHandle {
    Texture *texture;
    /* Counts the number of `reset()` call since the last use.
     * The texture memory is deallocated after a certain number of cycles. */
    int unused_cycles;
  };

  /* Pool of texture ready to be reused. */
  Vector<TextureHandle> pool_;
  /* List of in use transient textures. Tracked on each reset() to check memory leaks. */
  Vector<Texture *> acquired_transient_;
  /* List of in use persistent textures. Forcibly invalidated on reset(force_free=true). */
  Vector<Texture *> acquired_persistent_;

public:
  ~TexturePoolImpl();

  /* Acquire a texture from the pool with the given characteristics. */
  Texture *acquire_texture(int width,
                           int height,
                           TextureFormat format,
                           eGPUTextureUsage usage = GPU_TEXTURE_USAGE_GENERAL,
                           eGPUTextureLifetime lifetime = GPU_TEXTURE_LIFETIME_TRANSIENT) override;

  /* Release the texture so that its memory can be reused at some other point. */
  void release_texture(Texture *tmp_tex) override;

  /* Switch lifetime of a texture from/to transient to/form persistent. */
  void make_texture_persistent(Texture *tex) override;
  void make_texture_transient(Texture *tex) override;

  /* Query whether a texture is resident with specific lifetime. */
  bool is_texture_persistent(Texture *tex) const override;
  bool is_texture_transient(Texture *tex) const override;

  /* Ensure no texture is still acquired and release unused textures.
   * If `force_free` is true, free all the texture memory inside the pool.
   * Otherwise, only unused textures will be freed. */
  void reset(bool force_free = false) override;
};

}  // namespace blender::gpu
