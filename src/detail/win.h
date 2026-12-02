#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <windows.h>

#include <string_view>

namespace junuo::base::detail
{
class UniqueHandle
{
public:
	UniqueHandle() = default;
	explicit UniqueHandle(HANDLE handle) : m_handle(handle) {}
	~UniqueHandle() { reset(); }

	UniqueHandle(const UniqueHandle&) = delete;
	UniqueHandle& operator=(const UniqueHandle&) = delete;

	UniqueHandle(UniqueHandle&& other) noexcept : m_handle(other.release()) {}
	UniqueHandle& operator=(UniqueHandle&& other) noexcept
	{
		if (this != &other)
			reset(other.release());
		return *this;
	}

	HANDLE get() const { return m_handle; }
	explicit operator bool() const { return m_handle != nullptr && m_handle != INVALID_HANDLE_VALUE; }

	HANDLE release()
	{
		HANDLE handle = m_handle;
		m_handle = nullptr;
		return handle;
	}

	void reset(HANDLE handle = nullptr)
	{
		if (m_handle != nullptr && m_handle != INVALID_HANDLE_VALUE)
			CloseHandle(m_handle);
		m_handle = handle;
	}

private:
	HANDLE m_handle = nullptr;
};

bool EqualsIgnoreCase(std::wstring_view left, std::wstring_view right);
bool IsReadableProtection(DWORD protect);
}