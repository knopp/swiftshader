// Copyright 2026 The SwiftShader Authors. All Rights Reserved.
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//    http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

#ifndef VK_DEVICE_MEMORY_EXTERNAL_OHOS_HPP_
#define VK_DEVICE_MEMORY_EXTERNAL_OHOS_HPP_

#include "VkBuffer.hpp"
#include "VkDevice.hpp"
#include "VkDeviceMemory.hpp"
#include "VkImage.hpp"

#include <native_buffer/native_buffer.h>

class OhosNativeBufferExternalMemory : public vk::DeviceMemory, public vk::ObjectBase<OhosNativeBufferExternalMemory, VkDeviceMemory>
{
public:
	struct AllocateInfo
	{
		bool importNativeBuffer = false;
		bool exportNativeBuffer = false;
		OH_NativeBuffer *nativeBuffer = nullptr;
		vk::Image *dedicatedImageHandle = nullptr;
		vk::Buffer *dedicatedBufferHandle = nullptr;

		AllocateInfo() = default;
		explicit AllocateInfo(const vk::DeviceMemory::ExtendedAllocationInfo &extendedAllocationInfo);
	};

	static const VkExternalMemoryHandleTypeFlagBits typeFlagBit = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OH_NATIVE_BUFFER_BIT_OHOS;

	static bool SupportsAllocateInfo(const vk::DeviceMemory::ExtendedAllocationInfo &extendedAllocationInfo)
	{
		AllocateInfo info(extendedAllocationInfo);
		return info.importNativeBuffer || info.exportNativeBuffer;
	}

	explicit OhosNativeBufferExternalMemory(const VkMemoryAllocateInfo *pCreateInfo, void *mem, const vk::DeviceMemory::ExtendedAllocationInfo &extendedAllocationInfo, vk::Device *pDevice);
	~OhosNativeBufferExternalMemory();

	VkResult allocateBuffer() override;
	void freeBuffer() override;

	VkExternalMemoryHandleTypeFlagBits getFlagBit() const override { return typeFlagBit; }

	VkResult exportOhosNativeBuffer(OH_NativeBuffer **pBuffer) const override final;

	static VkFormat GetVkFormatFromOhosFormat(int32_t ohosFormat);
	static int32_t GetOhosFormatFromVkFormat(VkFormat format);
	static uint64_t GetOhosUsageFromVkImageFlags(VkImageCreateFlags createFlags, VkImageUsageFlags usageFlags);
	static VkResult GetOhosNativeBufferFormatProperties(const OH_NativeBuffer_Config &config, VkNativeBufferFormatPropertiesOHOS *pFormat);
	static VkResult GetOhosNativeBufferProperties(VkDevice &device, const OH_NativeBuffer *buffer, VkNativeBufferPropertiesOHOS *pProperties);

	bool hasExternalImagePlanes() const override final { return true; }
	int externalImageRowPitchBytes(VkImageAspectFlagBits aspect) const override final;
	VkDeviceSize externalImageMemoryOffset(VkImageAspectFlagBits aspect) const override final;

#ifdef SWIFTSHADER_DEVICE_MEMORY_REPORT
	bool isImport() const override
	{
		return allocateInfo.importNativeBuffer;
	}
	uint64_t getMemoryObjectId() const override;
#endif  // SWIFTSHADER_DEVICE_MEMORY_REPORT

private:
	VkResult importOhosNativeBuffer(OH_NativeBuffer *buffer, void **pBuffer);
	VkResult allocateOhosNativeBuffer(size_t size, void **pBuffer);

	OH_NativeBuffer *nativeBuffer = nullptr;
	OH_NativeBuffer_Config config = {};
	bool mapped = false;
	AllocateInfo allocateInfo;
};

#endif  // VK_DEVICE_MEMORY_EXTERNAL_OHOS_HPP_
