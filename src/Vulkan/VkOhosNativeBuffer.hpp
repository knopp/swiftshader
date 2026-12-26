// Copyright 2026 The Flutter Authors. All rights reserved.
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef VK_OHOS_NATIVE_BUFFER_HPP_
#define VK_OHOS_NATIVE_BUFFER_HPP_

#ifdef __OHOS__

#include <native_buffer/native_buffer.h>
#include <native_window/buffer_handle.h>
#include <vulkan/vulkan.h>

#ifndef VK_OHOS_native_buffer
#define VK_OHOS_native_buffer 1
#define VK_OHOS_NATIVE_BUFFER_SPEC_VERSION 1
#define VK_OHOS_NATIVE_BUFFER_EXTENSION_NAME "VK_OHOS_native_buffer"

#define VK_STRUCTURE_TYPE_NATIVE_BUFFER_OHOS 1000453001
#define VK_STRUCTURE_TYPE_SWAPCHAIN_IMAGE_CREATE_INFO_OHOS 1000453002
#define VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PRESENTATION_PROPERTIES_OHOS 1000453003

typedef VkFlags VkSwapchainImageUsageFlagsOHOS;

typedef struct VkNativeBufferOHOS
{
	VkStructureType sType;
	const void *pNext;
	BufferHandle *handle;
} VkNativeBufferOHOS;

typedef struct VkSwapchainImageCreateInfoOHOS
{
	VkStructureType sType;
	const void *pNext;
	VkSwapchainImageUsageFlagsOHOS usage;
} VkSwapchainImageCreateInfoOHOS;

typedef struct VkPhysicalDevicePresentationPropertiesOHOS
{
	VkStructureType sType;
	const void *pNext;
	VkBool32 sharedImage;
} VkPhysicalDevicePresentationPropertiesOHOS;

extern "C" {
VKAPI_ATTR VkResult VKAPI_CALL vkGetSwapchainGrallocUsageOHOS(
    VkDevice device,
    VkFormat format,
    VkImageUsageFlags imageUsage,
    uint64_t *grallocUsage);
VKAPI_ATTR VkResult VKAPI_CALL vkAcquireImageOHOS(
    VkDevice device,
    VkImage image,
    int32_t nativeFenceFd,
    VkSemaphore semaphore,
    VkFence fence);
VKAPI_ATTR VkResult VKAPI_CALL vkQueueSignalReleaseImageOHOS(
    VkQueue queue,
    uint32_t waitSemaphoreCount,
    const VkSemaphore *pWaitSemaphores,
    VkImage image,
    int32_t *pNativeFenceFd);
VKAPI_ATTR VkResult VKAPI_CALL vkSetNativeFenceFdOpenHarmony(
    VkDevice device,
    int32_t nativeFenceFd,
    VkSemaphore semaphore,
    VkFence fence);
VKAPI_ATTR VkResult VKAPI_CALL vkGetNativeFenceFdOpenHarmony(
    VkQueue queue,
    uint32_t waitSemaphoreCount,
    const VkSemaphore *pWaitSemaphores,
    VkImage image,
    int32_t *pNativeFenceFd);
}
#endif  // VK_OHOS_native_buffer

#endif  // __OHOS__

#endif  // VK_OHOS_NATIVE_BUFFER_HPP_
