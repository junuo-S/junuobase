#pragma once

#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#if defined(JUNUOBASE_BUILD)
#define JUNUOBASE_API __declspec(dllexport)
#else
#define JUNUOBASE_API __declspec(dllimport)
#endif

#if defined(_MSC_VER)
// Pimpl members are intentionally private; their types never cross the DLL boundary.
#pragma warning(push)
#pragma warning(disable : 4251)
#endif

/**
 * junuobase core layer: Windows platform primitives, no Qt.
 *
 * Error policy: queries return an empty value or false; operations that need
 * diagnostics take an optional std::string* errorMessage (UTF-8).
 */
namespace junuo::base::text
{
JUNUOBASE_API std::wstring Utf8ToWide(std::string_view utf8);
JUNUOBASE_API std::string WideToUtf8(std::wstring_view wide);
JUNUOBASE_API std::wstring AnsiToWide(std::string_view ansi);
JUNUOBASE_API std::string WideToAnsi(std::wstring_view wide);
JUNUOBASE_API std::string AnsiToUtf8(std::string_view ansi);
JUNUOBASE_API std::string Utf8ToAnsi(std::string_view utf8);

/** Hexadecimal text, uppercase by default. */
JUNUOBASE_API std::string ToHex(std::span<const std::uint8_t> bytes, bool upper = true);
JUNUOBASE_API std::string ToHex(std::uint64_t value, int minDigits = 2, bool upper = true);

/** Decodes hexadecimal text; ok reports whether the whole input was valid. */
JUNUOBASE_API std::vector<std::uint8_t> FromHex(std::string_view hex, bool* ok = nullptr);
}

namespace junuo::base::process
{
using ProcessId = std::uint32_t;
using Address = std::uintptr_t;

JUNUOBASE_API std::vector<ProcessId> FindIds(std::wstring_view processName);
JUNUOBASE_API std::unordered_map<ProcessId, ProcessId> Parents(std::wstring_view processName);
JUNUOBASE_API std::vector<ProcessId> ThreadIds(ProcessId processId);
JUNUOBASE_API std::vector<ProcessId> VisibleWindowIds();

JUNUOBASE_API std::wstring ExecutablePath(ProcessId processId);
JUNUOBASE_API Address ModuleBase(ProcessId processId, std::wstring_view moduleName);
JUNUOBASE_API bool Is64BitExecutable(std::wstring_view executablePath);
JUNUOBASE_API std::string FileVersion(std::wstring_view executablePath);
JUNUOBASE_API std::wstring ExecutableDirectory();

/** Disk files currently opened by the process. */
JUNUOBASE_API std::vector<std::wstring> OpenFiles(ProcessId processId);

JUNUOBASE_API bool InjectDll(ProcessId processId, std::wstring_view modulePath, std::string* errorMessage = nullptr);

/**
 * Suspends every live thread of a process and rewrites instruction pointers
 * that fall inside a patched region, so a patch can be installed atomically.
 */
class JUNUOBASE_API ThreadSuspender
{
public:
	explicit ThreadSuspender(ProcessId processId);
	~ThreadSuspender();

	ThreadSuspender(const ThreadSuspender&) = delete;
	ThreadSuspender& operator=(const ThreadSuspender&) = delete;

	bool Suspend(std::string* errorMessage = nullptr);
	bool complete() const;

	/** Moves instruction pointers inside [regionStart, regionStart + regionSize) to replacement. */
	void Relocate(void* regionStart, std::size_t regionSize, void* replacement);

	void Resume();

private:
	struct Impl;
	std::unique_ptr<Impl> m_impl;
};
}

/**
 * Process memory primitives, independent from process discovery so a caller can
 * work with an already opened HANDLE.
 */
namespace junuo::base::memory
{
using Address = process::Address;

JUNUOBASE_API bool IsInProcess(void* process, const void* address);
JUNUOBASE_API bool Read(void* process, Address address, void* buffer, std::size_t size);
JUNUOBASE_API bool IsReadable(const void* address);

/** Little-endian pointer from raw bytes. */
JUNUOBASE_API Address FromBytes(std::span<const std::uint8_t> bytes);

/**
 * Scans committed readable memory for a masked byte pattern. The mask is
 * optional; maxCount bounds the result so a broad pattern cannot exhaust memory.
 */
JUNUOBASE_API std::vector<Address> Scan(process::ProcessId processId, std::span<const std::uint8_t> pattern,
                                        std::span<const std::uint8_t> mask = {},
                                        Address maxAddress = static_cast<Address>(-1),
                                        std::size_t maxCount = 1);
}

struct _SECURITY_ATTRIBUTES;

namespace junuo::base::ipc
{
/**
 * Restricts an IPC object to SYSTEM and the current logon session, with a
 * mandatory label that blocks lower integrity processes from connecting.
 */
class JUNUOBASE_API LocalSecurity
{
public:
	LocalSecurity();
	~LocalSecurity();

	LocalSecurity(const LocalSecurity&) = delete;
	LocalSecurity& operator=(const LocalSecurity&) = delete;

	bool valid() const;

	/** SECURITY_ATTRIBUTES* for CreateNamedPipeW / CreateFileW; null when invalid. */
	_SECURITY_ATTRIBUTES* attributes();

private:
	struct Impl;
	std::unique_ptr<Impl> m_impl;
};
}

#if defined(_MSC_VER)
#pragma warning(pop)
#endif
