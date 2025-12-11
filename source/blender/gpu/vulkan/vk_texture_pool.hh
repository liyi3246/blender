/* SPDX-FileCopyrightText: 2025 Blender Authors
 *
 * SPDX-License-Identifier: GPL-2.0-or-later */

/** \file
 * \ingroup gpu
 */

#pragma once

#include "gpu_texture_pool_private.hh"

namespace blender::gpu {

class VKTexturePool : public TexturePool {
  /* ... */

 public:
  VKTexturePool();
  ~VKTexturePool();

  Texture *acquire_texture(int width,
                           int height,
                           TextureFormat format,
                           eGPUTextureUsage usage = GPU_TEXTURE_USAGE_GENERAL,
                           eGPUTextureLifetime lifetime = GPU_TEXTURE_LIFETIME_TRANSIENT) override;

  void release_texture(Texture *tmp_tex) override;

  void make_texture_persistent(Texture *tex) override;
  void make_texture_transient(Texture *tex) override;

  bool is_texture_persistent(Texture *tex) const override;
  bool is_texture_transient(Texture *tex) const override;

  void reset(bool force_free = false) override;
};

}  // namespace blender::gpu
