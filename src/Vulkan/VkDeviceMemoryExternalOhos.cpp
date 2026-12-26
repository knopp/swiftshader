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

#include "VkDeviceMemoryExternalOhos.hpp"

#include "VkDestroy.hpp"
#include "VkFormat.hpp"
#include "VkObject.hpp"
#include "VkPhysicalDevice.hpp"
#include "VkStringify.hpp"
#include "System/Debug.hpp"

#include <algorithm>

namespace {

VkFormatFeatureFlags GetVkFormatFeaturesFromOhosFormat(int32_t ohosFormat)
{
	VkFormat format = OhosNativeBufferExternalMemory::GetVkFormatFromOhosFormat(ohosFormat);
	if(format == VK_FORMAT_UNDEFINED)
	{
		return 0;
	}

	VkFormatProperties formatProperties = {};
	vk::PhysicalDevice::GetFormatProperties(vk::Format(format), &formatProperties);

	return formatProperties.linearTilingFeatures |
	       formatProperties.optimalTilingFeatures |
	       formatProperties.bufferFeatures;
}

}  // namespace

OhosNativeBufferExternalMemory::AllocateInfo::AllocateInfo(const vk::DeviceMemory::ExtendedAllocationInfo &extendedAllocationInfo)
{
	if(extendedAllocationInfo.importOhosNativeBufferInfo)
	{
		importNativeBuffer = true;
		nativeBuffer = extendedAllocationInfo.importOhosNativeBufferInfo->buffer;
	}

	if(extendedAllocationInfo.exportMemoryAllocateInfo)
	{
		if((extendedAllocationInfo.exportMemoryAllocateInfo->handleTypes & VK_EXTERNAL_MEMORY_HANDLE_TYPE_OH_NATIVE_BUFFER_BIT_OHOS) != 0)
		{
			exportNativeBuffer = true;
		}
	}

	if(extendedAllocationInfo.dedicatedAllocateInfo)
	{
		dedicatedImageHandle = vk::Cast(extendedAllocationInfo.dedicatedAllocateInfo->image);
		dedicatedBufferHandle = vk::Cast(extendedAllocationInfo.dedicatedAllocateInfo->buffer);
	}
}

OhosNativeBufferExternalMemory::OhosNativeBufferExternalMemory(
    const VkMemoryAllocateInfo *pCreateInfo,
    void *mem,
    const vk::DeviceMemory::ExtendedAllocationInfo &extendedAllocationInfo,
    vk::Device *pDevice)
    : vk::DeviceMemory(pCreateInfo, extendedAllocationInfo, pDevice)
    , allocateInfo(extendedAllocationInfo)
{
}

OhosNativeBufferExternalMemory::~OhosNativeBufferExternalMemory()
{
	freeBuffer();
}

VkResult OhosNativeBufferExternalMemory::allocateBuffer()
{
	if(allocateInfo.importNativeBuffer)
	{
		return importOhosNativeBuffer(allocateInfo.nativeBuffer, &buffer);
	}

	ASSERT(allocateInfo.exportNativeBuffer);
	return allocateOhosNativeBuffer(allocationSize, &buffer);
}

void OhosNativeBufferExternalMemory::freeBuffer()
{
	if(nativeBuffer != nullptr)
	{
		if(mapped)
		{
			OH_NativeBuffer_Unmap(nativeBuffer);
			mapped = false;
		}
		OH_NativeBuffer_Unreference(nativeBuffer);
		nativeBuffer = nullptr;
	}
	buffer = nullptr;
}

VkResult OhosNativeBufferExternalMemory::importOhosNativeBuffer(OH_NativeBuffer *inBuffer, void **pBuffer)
{
	if(inBuffer == nullptr)
	{
		return VK_ERROR_INVALID_EXTERNAL_HANDLE;
	}

	if(OH_NativeBuffer_Reference(inBuffer) != 0)
	{
		return VK_ERROR_INVALID_EXTERNAL_HANDLE;
	}

	nativeBuffer = inBuffer;
	OH_NativeBuffer_GetConfig(nativeBuffer, &config);

	void *virAddr = nullptr;
	if(OH_NativeBuffer_Map(nativeBuffer, &virAddr) != 0 || virAddr == nullptr)
	{
		OH_NativeBuffer_Unreference(nativeBuffer);
		nativeBuffer = nullptr;
		return VK_ERROR_INVALID_EXTERNAL_HANDLE;
	}

	mapped = true;
	*pBuffer = virAddr;
	return VK_SUCCESS;
}

VkResult OhosNativeBufferExternalMemory::allocateOhosNativeBuffer(size_t size, void **pBuffer)
{
	config = {};

	if(allocateInfo.dedicatedImageHandle != nullptr)
	{
		vk::Image *image = allocateInfo.dedicatedImageHandle;
		ASSERT(image->getArrayLayers() == 1);

		VkExtent3D extent = image->getExtent();
		config.width = static_cast<int32_t>(extent.width);
		config.height = static_cast<int32_t>(extent.height);
		config.format = GetOhosFormatFromVkFormat(image->getFormat());
		config.usage = static_cast<int32_t>(GetOhosUsageFromVkImageFlags(image->getFlags(), image->getUsage()));
		config.stride = 0;
	}
	else if(allocateInfo.dedicatedBufferHandle != nullptr)
	{
		vk::Buffer *buf = allocateInfo.dedicatedBufferHandle;
		config.width = static_cast<int32_t>(buf->getSize());
		config.height = 1;
		config.format = NATIVEBUFFER_PIXEL_FMT_BLOB;
		config.usage = static_cast<int32_t>(NATIVEBUFFER_USAGE_CPU_READ | NATIVEBUFFER_USAGE_CPU_WRITE | NATIVEBUFFER_USAGE_MEM_DMA);
		config.stride = 0;
	}
	else
	{
		config.width = static_cast<int32_t>(size);
		config.height = 1;
		config.format = NATIVEBUFFER_PIXEL_FMT_BLOB;
		config.usage = static_cast<int32_t>(NATIVEBUFFER_USAGE_CPU_READ | NATIVEBUFFER_USAGE_CPU_WRITE | NATIVEBUFFER_USAGE_MEM_DMA);
		config.stride = 0;
	}

	if(config.format == NATIVEBUFFER_PIXEL_FMT_BUTT)
	{
		return VK_ERROR_FORMAT_NOT_SUPPORTED;
	}

	nativeBuffer = OH_NativeBuffer_Alloc(&config);
	if(nativeBuffer == nullptr && config.format == NATIVEBUFFER_PIXEL_FMT_BLOB)
	{
		// Some OHOS display/gralloc backends do not support NATIVEBUFFER_PIXEL_FMT_BLOB;
		// fall back to a 1D RGBA_8888 allocation covering at least the requested byte size.
		const size_t byteSize = static_cast<size_t>(config.width > 0 ? config.width : 4);
		config.format = NATIVEBUFFER_PIXEL_FMT_RGBA_8888;
		config.width = static_cast<int32_t>((byteSize + 3) / 4);
		config.height = 1;
		config.stride = 0;
		nativeBuffer = OH_NativeBuffer_Alloc(&config);
	}
	if(nativeBuffer == nullptr)
	{
		return VK_ERROR_OUT_OF_HOST_MEMORY;
	}

	OH_NativeBuffer_GetConfig(nativeBuffer, &config);

	void *virAddr = nullptr;
	if(OH_NativeBuffer_Map(nativeBuffer, &virAddr) != 0 || virAddr == nullptr)
	{
		OH_NativeBuffer_Unreference(nativeBuffer);
		nativeBuffer = nullptr;
		return VK_ERROR_OUT_OF_HOST_MEMORY;
	}

	mapped = true;
	*pBuffer = virAddr;
	return VK_SUCCESS;
}

VkResult OhosNativeBufferExternalMemory::exportOhosNativeBuffer(OH_NativeBuffer **pBuffer) const
{
	if(nativeBuffer == nullptr || pBuffer == nullptr)
	{
		return VK_ERROR_INVALID_EXTERNAL_HANDLE;
	}

	if(OH_NativeBuffer_Reference(nativeBuffer) != 0)
	{
		return VK_ERROR_OUT_OF_HOST_MEMORY;
	}

	*pBuffer = nativeBuffer;
	return VK_SUCCESS;
}

VkFormat OhosNativeBufferExternalMemory::GetVkFormatFromOhosFormat(int32_t ohosFormat)
{
	switch(ohosFormat)
	{
	case NATIVEBUFFER_PIXEL_FMT_BLOB:
		return VK_FORMAT_UNDEFINED;
	case NATIVEBUFFER_PIXEL_FMT_RGBA_8888:
	case NATIVEBUFFER_PIXEL_FMT_RGBX_8888:
		return VK_FORMAT_R8G8B8A8_UNORM;
	case NATIVEBUFFER_PIXEL_FMT_BGRA_8888:
	case NATIVEBUFFER_PIXEL_FMT_BGRX_8888:
		return VK_FORMAT_B8G8R8A8_UNORM;
	case NATIVEBUFFER_PIXEL_FMT_RGB_565:
		return VK_FORMAT_R5G6B5_UNORM_PACK16;
	case NATIVEBUFFER_PIXEL_FMT_RGBA_1010102:
		return VK_FORMAT_A2B10G10R10_UNORM_PACK32;
	case NATIVEBUFFER_PIXEL_FMT_RGBA16_FLOAT:
		return VK_FORMAT_R16G16B16A16_SFLOAT;
	case NATIVEBUFFER_PIXEL_FMT_Y8:
		return VK_FORMAT_R8_UNORM;
	default:
		UNSUPPORTED("OhosNativeBufferExternalMemory::OH_NativeBuffer_Format %d", int(ohosFormat));
		return VK_FORMAT_UNDEFINED;
	}
}

int32_t OhosNativeBufferExternalMemory::GetOhosFormatFromVkFormat(VkFormat format)
{
	switch(format)
	{
	case VK_FORMAT_R8G8B8A8_UNORM:
	case VK_FORMAT_R8G8B8A8_SRGB:
		return NATIVEBUFFER_PIXEL_FMT_RGBA_8888;
	case VK_FORMAT_B8G8R8A8_UNORM:
	case VK_FORMAT_B8G8R8A8_SRGB:
		return NATIVEBUFFER_PIXEL_FMT_BGRA_8888;
	case VK_FORMAT_R5G6B5_UNORM_PACK16:
		return NATIVEBUFFER_PIXEL_FMT_RGB_565;
	case VK_FORMAT_A2B10G10R10_UNORM_PACK32:
		return NATIVEBUFFER_PIXEL_FMT_RGBA_1010102;
	case VK_FORMAT_R16G16B16A16_SFLOAT:
		return NATIVEBUFFER_PIXEL_FMT_RGBA16_FLOAT;
	case VK_FORMAT_R8_UNORM:
		return NATIVEBUFFER_PIXEL_FMT_Y8;
	default:
		UNSUPPORTED("OhosNativeBufferExternalMemory::VkFormat %d", int(format));
		return NATIVEBUFFER_PIXEL_FMT_BUTT;
	}
}

uint64_t OhosNativeBufferExternalMemory::GetOhosUsageFromVkImageFlags(VkImageCreateFlags /*createFlags*/, VkImageUsageFlags usageFlags)
{
	uint64_t usage = NATIVEBUFFER_USAGE_CPU_READ | NATIVEBUFFER_USAGE_CPU_WRITE | NATIVEBUFFER_USAGE_MEM_DMA;

	if((usageFlags & (VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT)) != 0)
	{
		usage |= NATIVEBUFFER_USAGE_HW_RENDER;
	}
	if((usageFlags & (VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_INPUT_ATTACHMENT_BIT)) != 0)
	{
		usage |= NATIVEBUFFER_USAGE_HW_TEXTURE;
	}

	return usage;
}

VkResult OhosNativeBufferExternalMemory::GetOhosNativeBufferFormatProperties(
    const OH_NativeBuffer_Config &config,
    VkNativeBufferFormatPropertiesOHOS *pFormat)
{
	VkFormat vkFormat = GetVkFormatFromOhosFormat(config.format);

	pFormat->format = vkFormat;
	pFormat->externalFormat = (vkFormat != VK_FORMAT_UNDEFINED || config.format == NATIVEBUFFER_PIXEL_FMT_BLOB)
	                              ? 0
	                              : static_cast<uint64_t>(config.format);
	pFormat->formatFeatures = GetVkFormatFeaturesFromOhosFormat(config.format);
	pFormat->samplerYcbcrConversionComponents = {
		VK_COMPONENT_SWIZZLE_IDENTITY,
		VK_COMPONENT_SWIZZLE_IDENTITY,
		VK_COMPONENT_SWIZZLE_IDENTITY,
		VK_COMPONENT_SWIZZLE_IDENTITY,
	};
	pFormat->suggestedYcbcrModel = VK_SAMPLER_YCBCR_MODEL_CONVERSION_RGB_IDENTITY;
	pFormat->suggestedYcbcrRange = VK_SAMPLER_YCBCR_RANGE_ITU_FULL;
	pFormat->suggestedXChromaOffset = VK_CHROMA_LOCATION_COSITED_EVEN;
	pFormat->suggestedYChromaOffset = VK_CHROMA_LOCATION_COSITED_EVEN;

	return VK_SUCCESS;
}

VkResult OhosNativeBufferExternalMemory::GetOhosNativeBufferProperties(
    VkDevice &device,
    const OH_NativeBuffer *buffer,
    VkNativeBufferPropertiesOHOS *pProperties)
{
	if(buffer == nullptr || pProperties == nullptr)
	{
		return VK_ERROR_INVALID_EXTERNAL_HANDLE;
	}

	OH_NativeBuffer_Config config = {};
	OH_NativeBuffer_GetConfig(const_cast<OH_NativeBuffer *>(buffer), &config);

	VkBaseOutStructure *ext = reinterpret_cast<VkBaseOutStructure *>(pProperties->pNext);
	while(ext != nullptr)
	{
		switch(ext->sType)
		{
		case VK_STRUCTURE_TYPE_NATIVE_BUFFER_FORMAT_PROPERTIES_OHOS:
			{
				VkResult result = GetOhosNativeBufferFormatProperties(
				    config, reinterpret_cast<VkNativeBufferFormatPropertiesOHOS *>(ext));
				if(result != VK_SUCCESS)
				{
					return result;
				}
			}
			break;
		default:
			UNSUPPORTED("pProperties->pNext sType = %s", vk::Stringify(ext->sType).c_str());
			break;
		}
		ext = ext->pNext;
	}

	pProperties->memoryTypeBits = vk::MEMORY_TYPE_GENERIC_BIT;

	if(config.format == NATIVEBUFFER_PIXEL_FMT_BLOB)
	{
		pProperties->allocationSize = std::max<VkDeviceSize>(
		    config.width > 0 ? static_cast<VkDeviceSize>(config.width) : 0,
		    config.stride > 0 ? static_cast<VkDeviceSize>(config.stride) : 0);
		return VK_SUCCESS;
	}

	VkFormat vkFormat = GetVkFormatFromOhosFormat(config.format);
	VkDeviceSize strideBytes = config.stride > 0
	                               ? static_cast<VkDeviceSize>(config.stride)
	                               : (vkFormat != VK_FORMAT_UNDEFINED
	                                      ? static_cast<VkDeviceSize>(config.width) * vk::Format(vkFormat).bytes()
	                                      : 0);
	VkDeviceSize bufferSize = strideBytes * (config.height > 0 ? static_cast<VkDeviceSize>(config.height) : 0);

	if(vkFormat != VK_FORMAT_UNDEFINED && config.width > 0 && config.height > 0)
	{
		VkImageCreateInfo info = {};
		info.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
		info.imageType = VK_IMAGE_TYPE_2D;
		info.format = vkFormat;
		info.extent.width = static_cast<uint32_t>(config.width);
		info.extent.height = static_cast<uint32_t>(config.height);
		info.extent.depth = 1;
		info.mipLevels = 1;
		info.arrayLayers = 1;
		info.samples = VK_SAMPLE_COUNT_1_BIT;
		info.tiling = VK_IMAGE_TILING_OPTIMAL;
		info.usage = VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;

		VkImage image{ VK_NULL_HANDLE };
		VkResult result = vk::Image::Create(vk::NULL_ALLOCATION_CALLBACKS, &info, &image, vk::Cast(device));
		if(result == VK_SUCCESS)
		{
			bufferSize = std::max(bufferSize, vk::Cast(image)->getMemoryRequirements().size);
			vk::destroy(image, vk::NULL_ALLOCATION_CALLBACKS);
		}
	}

	pProperties->allocationSize = bufferSize;
	return VK_SUCCESS;
}

int OhosNativeBufferExternalMemory::externalImageRowPitchBytes(VkImageAspectFlagBits /*aspect*/) const
{
	if(config.stride > 0)
	{
		return config.stride;
	}

	VkFormat vkFormat = GetVkFormatFromOhosFormat(config.format);
	if(vkFormat != VK_FORMAT_UNDEFINED && config.width > 0)
	{
		return config.width * vk::Format(vkFormat).bytes();
	}

	return 0;
}

VkDeviceSize OhosNativeBufferExternalMemory::externalImageMemoryOffset(VkImageAspectFlagBits /*aspect*/) const
{
	return 0;
}

#ifdef SWIFTSHADER_DEVICE_MEMORY_REPORT
uint64_t OhosNativeBufferExternalMemory::getMemoryObjectId() const
{
	return nativeBuffer ? static_cast<uint64_t>(OH_NativeBuffer_GetSeqNum(nativeBuffer)) : 0;
}
#endif  // SWIFTSHADER_DEVICE_MEMORY_REPORT
