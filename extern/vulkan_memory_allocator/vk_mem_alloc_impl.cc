/* SPDX-FileCopyrightText: 2022 Blender Foundation
 *
 * SPDX-License-Identifier: GPL-2.0-or-later */

#include <cstdio>

#define VOLK_CPP_NAMESPACE volk
#define VOLK_NO_DEVICE_PROTOTYPES
#include "volk.h"
using namespace VOLK_CPP_NAMESPACE;

#define VMA_IMPLEMENTATION

/* 
 * Disabling internal asserts of VMA. 
 * 
 * Blender can destroy logical device before all the resources are freed. This is because static
 * resources are freed as a last step during quitting. As long as Vulkan isn't feature complete
 * we don't want to change this behavior. So for now we just disable the asserts.
 */
#define VMA_ASSERT(test)

#include "vk_mem_alloc.h"
