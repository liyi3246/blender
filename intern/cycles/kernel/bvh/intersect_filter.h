/* SPDX-FileCopyrightText: 2025 Blender Foundation
 *
 * SPDX-License-Identifier: Apache-2.0 */

/* Intersection and filtering functions for hardware ray-trace style of API.
 *
 * Filter functions are invoked for an intersection to give BVH traversal hints whether
 * traversal is to continue. Returning true from filter functions means the intersection is
 * filtered (ignored) and the traversal is to continue.
 *
 * Note on the template parameters
 * ===============================
 *
 * perform_intersection_tests controls whether checks that are typically are performed during
 * intersection are to be done here. This flag needs to be true in cases when the intersection is
 * done by the hardware (no custom intersection function provided) so that the filter will reject
 * self intersection, perform shadow linking tests, and so on. */

#pragma once

#include "kernel/bvh/util.h"
#include "kernel/globals.h"
#include "kernel/integrator/state.h"
#include "kernel/types.h"

CCL_NAMESPACE_BEGIN

struct BVHPayload {
  /* Primitives for the self-intersections. */
  RaySelfPrimitives self;

  /* Ray visibility flags and time. */
  uint ray_visibility;

  // XXX: Only for the HIP-RT and could be skipped for other backends which have Ray pointer?
  // The `self` could also then be accessed via the ray for those backends?
  float ray_time;
};

struct BVHShadowAllPayload {
  // XXX: Metal does not support derived classes, but composition caused performance issues in the
  // past: https://projects.blender.org/blender/blender/issues/136811
  BVHPayload base;

  IntegratorShadowState state;

  /* The maximum number of transparent intersections to consider: if there are more intersections
   * than this value all light is considered blocked. */
  uint max_transparent_hits;  // XXX: ushort to lower memory footprint?
  /* The number of transparent intersection tested during BVH traversal. It might be higher than
   * the number of recorded intersections. */
  uint num_transparent_hits = 0;  // XXX: ushort to lower memory footprint?

  /* Maximum intersection distance t for intersections that are to be recorded.
   * If intersection exceeds this value it is not recoded. */
  float max_record_isect_t;

  /* An index within shadow state's shadow_isect at which next intersection will be recorded. */
  int record_isect_index = 0;

  /* The number of intersections that has been attempted to be recorded.
   * It might be higher than the shadow_isect size, indicating that more invocations of the
   * intersection kernel is needed. It is different from the num_transparent_hits as it does not
   * include transparent curve intersections that are handled by accumulating throughput in the
   * filter function. */
  uint r_num_recorded_hits = 0;

  /* Accumulated throughput of transparent curve intersections.
   * Curves are using special optimization by baking their transparency and handling it in the
   * filter function. */
  float r_throughput = 1.0f;

  /* The light has been fully blocked. */
  bool is_fully_blocked = false;
};

/* Filter intersection with possibly transparent surface.
 *
 * If an opaque surface is hit returns false, stopping traversal. The scene intersection function
 * will consider the shadow ray to be blocked.
 * If a transparent surface is hit the intersection is recorded into the shadow_isect array in the
 * state. The closest N intersections are recorded. */
template<bool perform_intersection_tests, PrimitiveType enabled_primitive_type = PRIMITIVE_ALL>
ccl_device_inline bool bvh_shadow_all_filter(KernelGlobals kg,
                                             ccl_ray_data BVHShadowAllPayload &ccl_restrict
                                                 payload,
                                             const Intersection isect)

{
  IntegratorShadowState state = payload.state;

  if constexpr (perform_intersection_tests) {
#if defined(__SHADOW_LINKING__)
    if (intersection_skip_shadow_link(kg, payload.base.self, isect.object)) {
      return true;
    }
#endif

#if defined(__VISIBILITY_FLAG__)
    if ((kernel_data_fetch(objects, isect.object).visibility & payload.base.ray_visibility) == 0) {
      return true;
    }
#endif

    if (intersection_skip_self_shadow(payload.base.self, isect.object, isect.prim)) {
      return true;
    }
  }

#if !defined(__TRANSPARENT_SHADOWS__)
  /* No transparent shadows in the scene, all light is blocked and we can stop immediately. */
  payload.is_fully_blocked = true;
  return false;
#else
  /* Detect if this surface has a shader with transparent shadows. */
  /* TODO: optimize so primitive visibility flag indicates if the primitive has a transparent
   * shadow shader? */
  const int shader_flags = intersection_get_shader_flags(kg, isect.prim, isect.type);
  if ((shader_flags & SD_HAS_TRANSPARENT_SHADOW) == 0) {
    /* No transparent shadows for the shader, all light is blocked and we can stop immediately. */
    payload.is_fully_blocked = true;
    return false;
  }

  /* If the intersection is already recoded ignore it completely: don't update throughput as it has
   * been already updated. But also don't count it for num_hits as that could result in situation
   * when the same ray will be considered transparent when spatial split is off, and be opaque when
   * spatial split is on. */
  if (intersection_skip_shadow_already_recoded(
          state, isect.object, isect.prim, payload.r_num_recorded_hits))
  {
    return true;
  }

  /* Only count transparent bounces, volume bounds bounces are counted when shading. */
  payload.num_transparent_hits += !(shader_flags & SD_HAS_ONLY_VOLUME);
  if (payload.num_transparent_hits > payload.max_transparent_hits) {
    /* The maximum number of intersections has been reached, consider that all light has been
     * blocked. */
    payload.is_fully_blocked = true;
    return false;
  }

#  if defined(__HAIR__)
  if constexpr (enabled_primitive_type & PRIMITIVE_CURVE) {
    /* Always use baked shadow transparency for curves. */
    if (isect.type & PRIMITIVE_CURVE) {
      payload.r_throughput *= intersection_curve_shadow_transparency(
          kg, isect.object, isect.prim, isect.type, isect.u);

      if (payload.r_throughput < CURVE_SHADOW_TRANSPARENCY_CUTOFF) {
        /* Light attenuated too much through the curve intersections, assume all light is blocked
         * and do early output. */
        payload.is_fully_blocked = true;
        return false;
      }

      /* Don't record the intersection as the throughput has been already modified here.
       * Simply continue BVH traversal for other intersections. */
      return true;
    }
  }
#  endif

  /* Always increase the number of recorded hits, even beyond the maximum, so that we can detect
   * this and trace another ray if needed. */
  ++payload.r_num_recorded_hits;

  const uint max_record_hits = (uint)INTEGRATOR_SHADOW_ISECT_SIZE;
  if (payload.r_num_recorded_hits <= max_record_hits || isect.t < payload.max_record_isect_t) {
    integrator_state_write_shadow_isect(state, &isect, payload.record_isect_index);

    if (payload.r_num_recorded_hits >= max_record_hits) {
      /* If the maximum number of hits is reached, find the furthest intersection to replace it
       * with the next closer one. We want N closest intersections. */
      int record_isect_index = 0;
      float tmax_hits = INTEGRATOR_STATE_ARRAY(state, shadow_isect, 0, t);
      for (int i = 1; i < max_record_hits; ++i) {
        const float isect_t = INTEGRATOR_STATE_ARRAY(state, shadow_isect, i, t);
        if (isect_t > tmax_hits) {
          record_isect_index = i;
          tmax_hits = isect_t;
        }
      }
      payload.max_record_isect_t = tmax_hits;
      payload.record_isect_index = record_isect_index;
    }
    else {
      payload.record_isect_index = payload.r_num_recorded_hits;
    }
  }

  return true;
#endif
}

CCL_NAMESPACE_END
