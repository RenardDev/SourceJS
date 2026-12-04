#pragma once

// Compatibility profile (4.1): the canonical reserved include guard is intentional.
#ifndef _SOURCEJSTRACYPLATFORM_H_
#define _SOURCEJSTRACYPLATFORM_H_

// C++
#include <cstddef>
#include <cstdlib>

// Tracy requires these exact allocator hooks in its namespace.
namespace tracy {

	// The system allocator needs no initialization or teardown on behalf of Tracy.
	inline void PlatformAllocatorInit() noexcept {
	}

	inline void PlatformAllocatorFinalize() noexcept {
	}

	inline void PlatformAllocatorThreadInit() noexcept {
	}

	inline void PlatformAllocatorThreadFinalize() noexcept {
	}

	inline void* PlatformMalloc(const std::size_t unSize) noexcept {
		return std::malloc(unSize);
	}

	inline void PlatformFree(void* const pAddress) noexcept {
		std::free(pAddress);
	}

	inline void* PlatformRealloc(void* const pAddress, const std::size_t unSize) noexcept {
		return std::realloc(pAddress, unSize);
	}

} // namespace tracy
#endif // _SOURCEJSTRACYPLATFORM_H_
