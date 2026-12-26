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

#ifndef VK_SW_SYNC_TIMELINE_HPP_
#define VK_SW_SYNC_TIMELINE_HPP_

#if defined(__linux__)

#	include <cstdint>
#	include <cstdio>
#	include <cstdlib>
#	include <fcntl.h>
#	include <sys/ioctl.h>
#	include <unistd.h>

namespace vk {

class SwSyncTimeline
{
public:
	SwSyncTimeline() = default;
	~SwSyncTimeline() { closeTimeline(); }

	SwSyncTimeline(const SwSyncTimeline &) = delete;
	SwSyncTimeline &operator=(const SwSyncTimeline &) = delete;

	bool ensureOpen()
	{
		if(!openAttempted)
		{
			openAttempted = true;
			const char *disableEnv = getenv("SWIFTSHADER_DISABLE_OHOS_SW_SYNC");
			if(disableEnv == nullptr || disableEnv[0] == '\0' || disableEnv[0] == '0')
			{
				timelineFd = open("/sys/kernel/debug/sync/sw_sync", O_RDWR | O_CLOEXEC);
			}
		}
		return timelineFd >= 0;
	}

	bool isOpen() const { return timelineFd >= 0; }

	int createFence(const char *prefix = "sw_vk")
	{
		if(!ensureOpen())
		{
			return -1;
		}
		CreateFenceData data = {};
		data.value = seq + 1;
		std::snprintf(data.name, sizeof(data.name), "%s_%u", prefix, data.value);
		data.fence = -1;
		if(ioctl(timelineFd, kIocCreateFence, &data) == 0 && data.fence >= 0)
		{
			seq = data.value;
			return data.fence;
		}
		return -1;
	}

	void increment(uint32_t inc = 1)
	{
		if(timelineFd >= 0 && inc > 0)
		{
			ioctl(timelineFd, kIocInc, &inc);
		}
	}

	void closeTimeline()
	{
		if(timelineFd >= 0)
		{
			close(timelineFd);
			timelineFd = -1;
		}
	}

private:
	struct CreateFenceData
	{
		uint32_t value;
		char name[32];
		int32_t fence;
	};

	static constexpr unsigned int kIocMagic = 'W';
	static constexpr unsigned long kIocCreateFence = _IOWR(kIocMagic, 0, CreateFenceData);
	static constexpr unsigned long kIocInc = _IOW(kIocMagic, 1, uint32_t);

	int timelineFd = -1;
	bool openAttempted = false;
	uint32_t seq = 0;
};

}  // namespace vk

#endif  // defined(__linux__)

#endif  // VK_SW_SYNC_TIMELINE_HPP_
