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

#ifndef VK_SEMAPHORE_EXTERNAL_SYNC_FD_HPP_
#define VK_SEMAPHORE_EXTERNAL_SYNC_FD_HPP_

#include <cerrno>
#include <poll.h>
#include <unistd.h>

namespace vk {

// External binary semaphore payload backed by a Linux kernel sync_file FD
// (VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_SYNC_FD_BIT).
class SyncFdExternalSemaphore : public BinarySemaphore::External
{
public:
	~SyncFdExternalSemaphore() override
	{
		closeFd();
	}

	VkResult init(bool /*initialState*/) override
	{
		return VK_SUCCESS;
	}

	VkResult importSyncFd(int fd) override
	{
		closeFd();
		// Per Vulkan spec, fd == -1 is valid for SYNC_FD and represents an already-signaled payload.
		syncFd = fd;
		return VK_SUCCESS;
	}

	VkResult exportSyncFd(int *pFd) override
	{
		*pFd = syncFd;
		syncFd = -1;
		return VK_SUCCESS;
	}

	bool tryWait() override
	{
		if(syncFd < 0)
		{
			return true;
		}

		struct pollfd pfd = {};
		pfd.fd = syncFd;
		pfd.events = POLLIN;
		int ret;
		do
		{
			ret = poll(&pfd, 1, 0);
		} while(ret < 0 && errno == EINTR);

		if(ret > 0)
		{
			closeFd();
			return true;
		}
		if(ret < 0)
		{
			closeFd();
			return true;
		}
		return false;
	}

	void wait() override
	{
		if(syncFd < 0)
		{
			return;
		}

		struct pollfd pfd = {};
		pfd.fd = syncFd;
		pfd.events = POLLIN;
		int ret;
		do
		{
			ret = poll(&pfd, 1, -1);
		} while(ret < 0 && errno == EINTR);

		closeFd();
	}

	void signal() override
	{
		closeFd();
	}

private:
	void closeFd()
	{
		if(syncFd >= 0)
		{
			close(syncFd);
			syncFd = -1;
		}
	}

	int syncFd = -1;
};

}  // namespace vk

#endif  // VK_SEMAPHORE_EXTERNAL_SYNC_FD_HPP_
