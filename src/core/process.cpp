#include "junuobase/core.h"

#include "detail/win.h"

#include <psapi.h>
#include <tlhelp32.h>
#include <windows.h>

#include <algorithm>
#include <vector>

namespace junuo::base::detail
{
bool EqualsIgnoreCase(std::wstring_view left, std::wstring_view right)
{
	if (left.size() != right.size())
		return false;
	for (std::size_t index = 0; index < left.size(); ++index)
	{
		if (towlower(left[index]) != towlower(right[index]))
			return false;
	}
	return true;
}

bool IsReadableProtection(DWORD protect)
{
	if (protect == 0 || (protect & PAGE_NOACCESS) != 0 || (protect & PAGE_GUARD) != 0)
		return false;
	const DWORD base = protect & 0xFF;
	return base == PAGE_READONLY || base == PAGE_READWRITE || base == PAGE_WRITECOPY || base == PAGE_EXECUTE_READ ||
	       base == PAGE_EXECUTE_READWRITE || base == PAGE_EXECUTE_WRITECOPY;
}
}

namespace junuo::base::process
{
namespace
{
constexpr DWORD kSystemExtendedHandleInformation = 64;
constexpr LONG kStatusInfoLengthMismatch = static_cast<LONG>(0xC0000004);
constexpr std::size_t kScanChunkSize = 1024 * 1024;

struct SystemHandleEntry
{
	void* object;
	ULONG_PTR uniqueProcessId;
	ULONG_PTR handleValue;
	ULONG grantedAccess;
	USHORT creatorBackTraceIndex;
	USHORT objectTypeIndex;
	ULONG handleAttributes;
	ULONG reserved;
};

struct SystemHandleInformation
{
	ULONG_PTR numberOfHandles;
	SystemHandleEntry handles[1];
};

using NtQuerySystemInformationFn = LONG(NTAPI*)(ULONG, void*, ULONG, ULONG*);

NtQuerySystemInformationFn ResolveNtQuerySystemInformation()
{
	static NtQuerySystemInformationFn function = []() -> NtQuerySystemInformationFn {
		HMODULE module = GetModuleHandleW(L"ntdll.dll");
		if (module == nullptr)
			module = LoadLibraryW(L"ntdll.dll");
		if (module == nullptr)
			return nullptr;
		return reinterpret_cast<NtQuerySystemInformationFn>(GetProcAddress(module, "NtQuerySystemInformation"));
	}();
	return function;
}

bool NextProcessEntry(HANDLE snapshot, PROCESSENTRY32W& entry, bool first)
{
	entry.dwSize = sizeof(entry);
	return first ? Process32FirstW(snapshot, &entry) == TRUE : Process32NextW(snapshot, &entry) == TRUE;
}
}

std::vector<ProcessId> FindIds(std::wstring_view processName)
{
	std::vector<ProcessId> result;
	detail::UniqueHandle snapshot(CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0));
	if (!snapshot)
		return result;
	PROCESSENTRY32W entry = {};
	for (bool valid = NextProcessEntry(snapshot.get(), entry, true); valid; valid = NextProcessEntry(snapshot.get(), entry, false))
	{
		if (detail::EqualsIgnoreCase(entry.szExeFile, processName))
			result.push_back(static_cast<ProcessId>(entry.th32ProcessID));
	}
	return result;
}

std::unordered_map<ProcessId, ProcessId> Parents(std::wstring_view processName)
{
	std::unordered_map<ProcessId, ProcessId> result;
	detail::UniqueHandle snapshot(CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0));
	if (!snapshot)
		return result;
	PROCESSENTRY32W entry = {};
	for (bool valid = NextProcessEntry(snapshot.get(), entry, true); valid; valid = NextProcessEntry(snapshot.get(), entry, false))
	{
		if (detail::EqualsIgnoreCase(entry.szExeFile, processName))
			result.emplace(static_cast<ProcessId>(entry.th32ProcessID), static_cast<ProcessId>(entry.th32ParentProcessID));
	}
	return result;
}

std::vector<ProcessId> ThreadIds(ProcessId processId)
{
	std::vector<ProcessId> result;
	detail::UniqueHandle snapshot(CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0));
	if (!snapshot)
		return result;
	THREADENTRY32 entry = {};
	entry.dwSize = sizeof(entry);
	for (BOOL valid = Thread32First(snapshot.get(), &entry); valid == TRUE; valid = Thread32Next(snapshot.get(), &entry))
	{
		if (entry.th32OwnerProcessID == processId)
			result.push_back(static_cast<ProcessId>(entry.th32ThreadID));
	}
	return result;
}

std::vector<ProcessId> VisibleWindowIds()
{
	std::vector<ProcessId> result;
	EnumWindows(
	    [](HWND window, LPARAM parameter) -> BOOL {
		    if (IsWindowVisible(window) == FALSE)
			    return TRUE;
		    DWORD processId = 0;
		    GetWindowThreadProcessId(window, &processId);
		    if (processId != 0)
		    {
			    auto* ids = reinterpret_cast<std::vector<ProcessId>*>(parameter);
			    if (std::find(ids->begin(), ids->end(), static_cast<ProcessId>(processId)) == ids->end())
				    ids->push_back(static_cast<ProcessId>(processId));
		    }
		    return TRUE;
	    },
	    reinterpret_cast<LPARAM>(&result));
	return result;
}

std::wstring ExecutablePath(ProcessId processId)
{
	detail::UniqueHandle process(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, processId));
	if (!process)
		return std::wstring();
	DWORD capacity = MAX_PATH;
	while (capacity <= 32768)
	{
		std::wstring buffer(capacity, L'\0');
		DWORD size = capacity;
		if (QueryFullProcessImageNameW(process.get(), 0, buffer.data(), &size))
		{
			buffer.resize(size);
			return buffer;
		}
		if (GetLastError() != ERROR_INSUFFICIENT_BUFFER)
			break;
		capacity *= 2;
	}
	return std::wstring();
}

Address ModuleBase(ProcessId processId, std::wstring_view moduleName)
{
	detail::UniqueHandle process(OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, processId));
	if (!process)
		return 0;
	std::vector<HMODULE> modules(1024);
	DWORD needed = 0;
	if (!EnumProcessModules(process.get(), modules.data(), static_cast<DWORD>(modules.size() * sizeof(HMODULE)), &needed) || needed == 0)
		return 0;
	modules.resize(needed / sizeof(HMODULE));
	wchar_t name[MAX_PATH] = {};
	for (HMODULE module : modules)
	{
		if (GetModuleBaseNameW(process.get(), module, name, MAX_PATH) == 0)
			continue;
		if (detail::EqualsIgnoreCase(name, moduleName))
			return reinterpret_cast<Address>(module);
	}
	return 0;
}

bool Is64BitExecutable(std::wstring_view executablePath)
{
	detail::UniqueHandle file(CreateFileW(std::wstring(executablePath).c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
	                                      nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr));
	if (!file)
		return false;
	IMAGE_DOS_HEADER dosHeader = {};
	DWORD read = 0;
	if (!ReadFile(file.get(), &dosHeader, sizeof(dosHeader), &read, nullptr) || read != sizeof(dosHeader) || dosHeader.e_magic != IMAGE_DOS_SIGNATURE)
		return false;
	if (SetFilePointer(file.get(), dosHeader.e_lfanew, nullptr, FILE_BEGIN) == INVALID_SET_FILE_POINTER)
		return false;
	IMAGE_NT_HEADERS headers = {};
	if (!ReadFile(file.get(), &headers, sizeof(headers), &read, nullptr) || read != sizeof(headers) || headers.Signature != IMAGE_NT_SIGNATURE)
		return false;
	return headers.FileHeader.Machine == IMAGE_FILE_MACHINE_AMD64 || headers.FileHeader.Machine == IMAGE_FILE_MACHINE_ARM64;
}

std::string FileVersion(std::wstring_view executablePath)
{
	const std::wstring path(executablePath);
	const DWORD size = GetFileVersionInfoSizeW(path.c_str(), nullptr);
	if (size == 0)
		return std::string();
	std::vector<std::uint8_t> data(size);
	if (!GetFileVersionInfoW(path.c_str(), 0, size, data.data()))
		return std::string();
	VS_FIXEDFILEINFO* info = nullptr;
	UINT infoSize = 0;
	if (!VerQueryValueW(data.data(), L"\\", reinterpret_cast<void**>(&info), &infoSize) || info == nullptr || infoSize < sizeof(VS_FIXEDFILEINFO))
		return std::string();
	const DWORD high = info->dwFileVersionMS;
	const DWORD low = info->dwFileVersionLS;
	return std::to_string(HIWORD(high)) + "." + std::to_string(LOWORD(high)) + "." + std::to_string(HIWORD(low)) + "." + std::to_string(LOWORD(low));
}

std::wstring ExecutableDirectory()
{
	DWORD capacity = MAX_PATH;
	while (capacity <= 32768)
	{
		std::wstring buffer(capacity, L'\0');
		const DWORD length = GetModuleFileNameW(nullptr, buffer.data(), capacity);
		if (length == 0)
			return std::wstring();
		if (length < capacity)
		{
			buffer.resize(length);
			const std::size_t separator = buffer.find_last_of(L"\\/");
			return separator == std::wstring::npos ? std::wstring() : buffer.substr(0, separator);
		}
		capacity *= 2;
	}
	return std::wstring();
}

std::vector<std::wstring> OpenFiles(ProcessId processId)
{
	std::vector<std::wstring> paths;
	const NtQuerySystemInformationFn query = ResolveNtQuerySystemInformation();
	if (query == nullptr)
		return paths;

	std::vector<std::uint8_t> buffer(1 << 20);
	ULONG required = 0;
	LONG status = kStatusInfoLengthMismatch;
	for (int attempt = 0; attempt < 16 && status == kStatusInfoLengthMismatch; ++attempt)
	{
		status = query(kSystemExtendedHandleInformation, buffer.data(), static_cast<ULONG>(buffer.size()), &required);
		if (status == kStatusInfoLengthMismatch)
			buffer.resize(buffer.size() * 2);
	}
	if (status < 0)
		return paths;

	const auto* information = reinterpret_cast<const SystemHandleInformation*>(buffer.data());
	detail::UniqueHandle process(OpenProcess(PROCESS_DUP_HANDLE | PROCESS_QUERY_INFORMATION, FALSE, processId));
	if (!process)
		return paths;

	std::wstring pathBuffer(32768, L'\0');
	for (ULONG_PTR index = 0; index < information->numberOfHandles; ++index)
	{
		const SystemHandleEntry& entry = information->handles[index];
		if (entry.uniqueProcessId != processId)
			continue;
		HANDLE duplicated = nullptr;
		if (!DuplicateHandle(process.get(), reinterpret_cast<HANDLE>(entry.handleValue), GetCurrentProcess(), &duplicated, 0, FALSE, DUPLICATE_SAME_ACCESS))
			continue;
		if (GetFileType(duplicated) == FILE_TYPE_DISK)
		{
			const DWORD length = GetFinalPathNameByHandleW(duplicated, pathBuffer.data(), static_cast<DWORD>(pathBuffer.size()), FILE_NAME_OPENED);
			if (length > 0 && length < pathBuffer.size())
			{
				std::wstring path(pathBuffer.data(), length);
				if (path.rfind(L"\\\\?\\", 0) == 0)
					path.erase(0, 4);
				paths.push_back(std::move(path));
			}
		}
		CloseHandle(duplicated);
	}
	return paths;
}

bool InjectDll(ProcessId processId, std::wstring_view modulePath, std::string* errorMessage)
{
	if (modulePath.empty())
	{
		if (errorMessage != nullptr)
			*errorMessage = "empty module path";
		return false;
	}
	detail::UniqueHandle process(OpenProcess(PROCESS_CREATE_THREAD | PROCESS_VM_OPERATION | PROCESS_VM_WRITE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE,
	                                         processId));
	if (!process)
	{
		if (errorMessage != nullptr)
			*errorMessage = "cannot open target process, error " + std::to_string(GetLastError());
		return false;
	}

	const std::wstring path(modulePath);
	const std::size_t bytes = (path.size() + 1) * sizeof(wchar_t);
	void* remote = VirtualAllocEx(process.get(), nullptr, bytes, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
	if (remote == nullptr)
	{
		if (errorMessage != nullptr)
			*errorMessage = "cannot allocate remote memory, error " + std::to_string(GetLastError());
		return false;
	}

	bool ok = false;
	if (WriteProcessMemory(process.get(), remote, path.c_str(), bytes, nullptr) == TRUE)
	{
		HMODULE kernel = GetModuleHandleW(L"kernel32.dll");
		const auto loadLibrary = reinterpret_cast<LPTHREAD_START_ROUTINE>(kernel == nullptr ? nullptr : GetProcAddress(kernel, "LoadLibraryW"));
		if (loadLibrary != nullptr)
		{
			detail::UniqueHandle thread(CreateRemoteThread(process.get(), nullptr, 0, loadLibrary, remote, 0, nullptr));
			if (thread)
			{
				WaitForSingleObject(thread.get(), 20000);
				DWORD exitCode = 0;
				GetExitCodeThread(thread.get(), &exitCode);
				ok = exitCode != 0;
			}
		}
	}

	VirtualFreeEx(process.get(), remote, 0, MEM_RELEASE);
	if (!ok && errorMessage != nullptr)
		*errorMessage = "injecting module failed, error " + std::to_string(GetLastError());
	return ok;
}

struct ThreadSuspender::Impl
{
	struct Entry
	{
		detail::UniqueHandle handle;
		DWORD id = 0;
	};

	ProcessId processId = 0;
	std::vector<Entry> threads;
	bool complete = false;

	void Resume()
	{
		for (Entry& entry : threads)
		{
			if (entry.handle)
				ResumeThread(entry.handle.get());
			entry.handle.reset();
		}
		threads.clear();
		complete = false;
	}
};

ThreadSuspender::ThreadSuspender(ProcessId processId) : m_impl(std::make_unique<Impl>())
{
	m_impl->processId = processId;
}

ThreadSuspender::~ThreadSuspender()
{
	m_impl->Resume();
}

bool ThreadSuspender::Suspend(std::string* errorMessage)
{
	m_impl->Resume();
	const DWORD current = GetCurrentThreadId();
	for (const ProcessId id : ThreadIds(m_impl->processId))
	{
		if (id == current)
			continue;
		HANDLE rawThread = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_SET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, id);
		if (rawThread == nullptr)
			continue;
		Impl::Entry entry;
		entry.handle.reset(rawThread);
		entry.id = id;
		if (SuspendThread(entry.handle.get()) == static_cast<DWORD>(-1))
			continue;
		m_impl->threads.push_back(std::move(entry));
	}
	m_impl->complete = true;
	if (m_impl->threads.empty() && errorMessage != nullptr)
		*errorMessage = "no suspendable thread found";
	return !m_impl->threads.empty();
}

bool ThreadSuspender::complete() const
{
	return m_impl->complete;
}

void ThreadSuspender::Relocate(void* regionStart, std::size_t regionSize, void* replacement)
{
	const auto begin = reinterpret_cast<std::uintptr_t>(regionStart);
	const auto end = begin + regionSize;
	const auto target = reinterpret_cast<std::uintptr_t>(replacement);
	for (Impl::Entry& entry : m_impl->threads)
	{
		if (!entry.handle)
			continue;
		CONTEXT context = {};
		context.ContextFlags = CONTEXT_CONTROL;
		if (!GetThreadContext(entry.handle.get(), &context))
			continue;
#if defined(_M_X64) || defined(__x86_64__)
		if (context.Rip >= begin && context.Rip < end)
			context.Rip = target + (context.Rip - begin);
#elif defined(_M_ARM64) || defined(__aarch64__)
		if (context.Pc >= begin && context.Pc < end)
			context.Pc = target + (context.Pc - begin);
#endif
		SetThreadContext(entry.handle.get(), &context);
	}
}

void ThreadSuspender::Resume()
{
	m_impl->Resume();
}
}

namespace junuo::base::memory
{
namespace
{
constexpr std::size_t kScanChunkSize = 1024 * 1024;
}

bool IsInProcess(void* process, const void* address)
{
	MEMORY_BASIC_INFORMATION information = {};
	return VirtualQueryEx(static_cast<HANDLE>(process), address, &information, sizeof(information)) == sizeof(information);
}

bool Read(void* process, Address address, void* buffer, std::size_t size)
{
	if (process == nullptr || buffer == nullptr || size == 0)
		return false;
	SIZE_T read = 0;
	return ReadProcessMemory(static_cast<HANDLE>(process), reinterpret_cast<LPCVOID>(address), buffer, size, &read) == TRUE && read == size;
}

bool IsReadable(const void* address)
{
	MEMORY_BASIC_INFORMATION information = {};
	if (VirtualQuery(address, &information, sizeof(information)) != sizeof(information))
		return false;
	return information.State == MEM_COMMIT && detail::IsReadableProtection(information.Protect);
}

Address FromBytes(std::span<const std::uint8_t> bytes)
{
	Address address = 0;
	const std::size_t count = std::min<std::size_t>(bytes.size(), sizeof(Address));
	for (std::size_t index = 0; index < count; ++index)
		address |= static_cast<Address>(bytes[index]) << (index * 8);
	return address;
}

std::vector<Address> Scan(process::ProcessId processId, std::span<const std::uint8_t> pattern, std::span<const std::uint8_t> mask, Address maxAddress,
                          std::size_t maxCount)
{
	std::vector<Address> matches;
	if (pattern.empty() || maxCount == 0)
		return matches;
	if (!mask.empty() && mask.size() != pattern.size())
		return matches;

	detail::UniqueHandle process(OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, processId));
	if (!process)
		return matches;

	std::vector<std::uint8_t> buffer(kScanChunkSize);
	MEMORY_BASIC_INFORMATION information = {};
	Address cursor = 0;
	while (VirtualQueryEx(process.get(), reinterpret_cast<LPCVOID>(cursor), &information, sizeof(information)) == sizeof(information))
	{
		const Address regionBase = reinterpret_cast<Address>(information.BaseAddress);
		const Address regionEnd = regionBase + information.RegionSize;
		cursor = regionEnd;
		if (information.State == MEM_COMMIT && detail::IsReadableProtection(information.Protect))
		{
			Address current = regionBase;
			const Address limit = std::min(regionEnd, maxAddress == static_cast<Address>(-1) ? regionEnd : maxAddress + 1);
			while (current < limit)
			{
				const std::size_t request = static_cast<std::size_t>(std::min<Address>(kScanChunkSize, limit - current));
				SIZE_T read = 0;
				if (!ReadProcessMemory(process.get(), reinterpret_cast<LPCVOID>(current), buffer.data(), request, &read) || read < pattern.size())
					break;
				for (std::size_t offset = 0; offset + pattern.size() <= static_cast<std::size_t>(read); ++offset)
				{
					bool equal = true;
					for (std::size_t index = 0; index < pattern.size(); ++index)
					{
						const std::uint8_t expectedMask = mask.empty() ? 0xFF : mask[index];
						if ((buffer[offset + index] & expectedMask) != (pattern[index] & expectedMask))
						{
							equal = false;
							break;
						}
					}
					if (equal)
					{
						matches.push_back(current + offset);
						if (matches.size() >= maxCount)
							return matches;
					}
				}
				current += read;
			}
		}
		if (cursor > maxAddress)
			break;
	}
	return matches;
}
}