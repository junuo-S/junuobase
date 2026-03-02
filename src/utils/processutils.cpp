#include "processutils.h"

#ifdef _WIN32
#include <TlHelp32.h>
#include <Psapi.h>
#include <winver.h>
#endif
#include <algorithm>
#include <cstdio>
#include <vector>

#include "utils/stringutils.h"

#pragma comment(lib, "version")

static bool IsReadableProtect(DWORD protect)
{
	if (protect & PAGE_GUARD) return false;
	if (protect & PAGE_NOACCESS) return false;

	switch (protect & 0xFF)
	{
	case PAGE_READONLY:
	case PAGE_READWRITE:
	case PAGE_WRITECOPY:
	case PAGE_EXECUTE_READ:
	case PAGE_EXECUTE_READWRITE:
	case PAGE_EXECUTE_WRITECOPY:
		return true;
	default:
		return false;
	}
}

static void FindAllOccurrences(const uint8_t* data, size_t dataSize, const uint8_t* pat, size_t patSize, uintptr_t baseAddress, std::vector<uintptr_t>& outAddrs, size_t maxCount)
{
	if (!data || !pat || patSize == 0 || dataSize < patSize)
		return;

	const uint8_t* cur = data;
	const uint8_t* end = data + (dataSize - patSize);

	while (cur <= end)
	{
		const void* hit = std::search(cur, data + dataSize, pat, pat + patSize);
		if (hit == data + dataSize) break;

		auto offset = static_cast<size_t>(static_cast<const uint8_t*>(hit) - data);
		outAddrs.push_back(baseAddress + offset);
		if (outAddrs.size() >= maxCount)
			return;

		cur = static_cast<const uint8_t*>(hit) + 1; // 允许重叠匹配
	}
}

JUNUO_BEGIN_NAMESPACE_(junuobase)
JUNUO_BEGIN_NAMESPACE_(utils)

JUNUO_BASE_EXPORT DWORD GetProcessIdByName(const wchar_t* pName)
{
	HANDLE hSnapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
	if (INVALID_HANDLE_VALUE == hSnapshot)
		return NULL;
	PROCESSENTRY32 pe = { sizeof(pe) };
	for (BOOL ret = Process32First(hSnapshot, &pe); ret; ret = Process32Next(hSnapshot, &pe))
	{
		wchar_t exeFile[MAX_PATH];
		if (CharToWChar(pe.szExeFile, exeFile, MAX_PATH) && wcscmp(exeFile, pName) == 0)
		{
			CloseHandle(hSnapshot);
			return pe.th32ProcessID;
		}
	}
	CloseHandle(hSnapshot);
	return NULL;
}

JUNUO_BASE_EXPORT DWORD_PTR GetModuleAddress(const wchar_t* processName, const wchar_t* dllName)
{
	DWORD targetProcessId = GetProcessIdByName(processName);
	HANDLE hProcess = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, targetProcessId);
	if (hProcess == NULL)
		return NULL;

	HMODULE hModules[1024];
	DWORD cbNeeded;
	EnumProcessModules(hProcess, hModules, sizeof(hModules), &cbNeeded);
	for (int i = 0; i < cbNeeded / sizeof(HMODULE); i++)
	{
		wchar_t szModuleName[MAX_PATH];
		GetModuleBaseNameW(hProcess, hModules[i], szModuleName, sizeof(szModuleName) / sizeof(wchar_t));
		if (wcscmp(szModuleName, dllName) == 0)
		{
			DWORD_PTR baseAddress = (DWORD_PTR)hModules[i];
			CloseHandle(hProcess);
			return baseAddress;
		}
	}
	CloseHandle(hProcess);
	return NULL;
}

JUNUO_BASE_EXPORT std::wstring GetProcessName(DWORD processId)
{
	std::wstring processName;
	HANDLE hProcess = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, processId);
	if (hProcess != NULL)
	{
		wchar_t buffer[MAX_PATH];
		if (GetModuleFileNameExW(hProcess, NULL, buffer, MAX_PATH))
			processName = buffer;
		CloseHandle(hProcess);
	}
	return processName;
}

JUNUO_BASE_EXPORT std::wstring GetExecutablePath(DWORD processId)
{
	std::wstring executablePath;
	HANDLE hProcess = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, processId);
	if (hProcess == NULL)
		return executablePath;
	HMODULE hModule;
	DWORD cbNeeded;
	if (EnumProcessModules(hProcess, &hModule, sizeof(hModule), &cbNeeded))
	{
		wchar_t szProcessPath[MAX_PATH];
		if (GetModuleFileNameExW(hProcess, hModule, szProcessPath, MAX_PATH))
			executablePath = szProcessPath;
	}
	CloseHandle(hProcess);
	return executablePath;
}

JUNUO_BASE_EXPORT std::wstring GetExecutablePath(const wchar_t* processName)
{
	DWORD processId = GetProcessIdByName(processName);
	return GetExecutablePath(processId);
}

JUNUO_BASE_EXPORT std::string GetFileVersion(const wchar_t* fileName)
{
	std::string version;
	VS_FIXEDFILEINFO* pVsInfo;
	unsigned int iFileInfoSize = sizeof(VS_FIXEDFILEINFO);
	int iVerInfoSize = GetFileVersionInfoSizeW(fileName, NULL);
	if (iVerInfoSize == 0)
		return version;
	std::vector<char> verInfoBuffer(static_cast<size_t>(iVerInfoSize));
	if (GetFileVersionInfoW(fileName, 0, iVerInfoSize, verInfoBuffer.data()))
	{
		if (VerQueryValueA(verInfoBuffer.data(), "\\", (void**)&pVsInfo, &iFileInfoSize))
		{
			char versionBuffer[64] = { 0 };
			std::snprintf(versionBuffer, sizeof(versionBuffer), "%d.%d.%d.%d", HIWORD(pVsInfo->dwFileVersionMS), LOWORD(pVsInfo->dwFileVersionMS), HIWORD(pVsInfo->dwFileVersionLS), LOWORD(pVsInfo->dwFileVersionLS));
			version = versionBuffer;
		}
	}
	return version;
}

JUNUO_BASE_EXPORT std::wstring GetCurrentMoudlePath()
{
	HMODULE hModule = GetModuleHandle(NULL);
	std::wstring path;
	if (hModule != NULL)
	{
		WCHAR szPath[MAX_PATH];
		DWORD length = GetModuleFileNameW(hModule, szPath, MAX_PATH);
		if (length)
			path = szPath;
	}
	int index = path.find_last_of('\\');
	if (index == -1)
		index = path.find_last_of('/');
	if (index == -1)
		return std::wstring();
	return path.substr(0, index);
}

JUNUO_BASE_EXPORT BOOL IsWx64BitExecutable(const std::wstring& exePath)
{
	DWORD binaryType;
	if (GetBinaryTypeW(exePath.c_str(), &binaryType))
		return binaryType == SCS_64BIT_BINARY;
	return false;
}

JUNUO_BASE_EXPORT BOOL IsMemoryPageWritable(void* address)
{
	MEMORY_BASIC_INFORMATION mbi;
	if (VirtualQuery(address, &mbi, sizeof(mbi)))
	{
		return (mbi.Protect & PAGE_READWRITE) || (mbi.Protect & PAGE_WRITECOPY) ||
			(mbi.Protect & PAGE_EXECUTE_READWRITE) || (mbi.Protect & PAGE_EXECUTE_WRITECOPY);
	}
	return false;
}

JUNUO_BASE_EXPORT BOOL IsAddressInProcess(HANDLE hProcess, LPCVOID lpAddress)
{
	MEMORY_BASIC_INFORMATION mbi;
	if (VirtualQueryEx(hProcess, lpAddress, &mbi, sizeof(mbi)))
		return mbi.AllocationBase != nullptr;
	return FALSE;
}

JUNUO_BASE_EXPORT DWORD_PTR ByteArrayToAddress(BYTE* byte, size_t pointerLen)
{
	DWORD_PTR address = 0;
	for (size_t index = 0; index < pointerLen; index++)
	{
		long long temp = byte[pointerLen - 1 - index];
		address |= static_cast<DWORD_PTR>(temp) << (8 * (pointerLen - 1 - index));
	}
	return address;
}

JUNUO_BASE_EXPORT std::string DecToHex(size_t dec)
{
	static std::string hexBase = "0123456789ABCDEF";
	std::string result;
	while (dec != 0)
	{
		unsigned int temp = dec % 16;
		result.insert(result.begin(), hexBase[temp]);
		dec /= 16;
	}
	while (result.length() < 2)
		result.insert(result.begin(), '0');
	return result;
}

JUNUO_BASE_EXPORT std::vector<uintptr_t> PatternScanAllAddress(DWORD processId, const std::string& patternUtf8, uintptr_t maxAddress, size_t maxCount)
{
	std::vector<uintptr_t> addresses;
	if (maxCount == 0) return addresses;

	HANDLE hProcess = ::OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, processId);
	if (!hProcess) return addresses;

	const std::vector<uint8_t> pat(patternUtf8.begin(), patternUtf8.end());

	uintptr_t nextRegion = 0;
	MEMORY_BASIC_INFORMATION mbi{};

	while (nextRegion < maxAddress && addresses.size() < maxCount)
	{
		SIZE_T q = ::VirtualQueryEx(hProcess, reinterpret_cast<LPCVOID>(nextRegion), &mbi, sizeof(mbi));
		if (q == 0) break;

		uintptr_t regionBase = reinterpret_cast<uintptr_t>(mbi.BaseAddress);
		uintptr_t regionEnd = regionBase + static_cast<uintptr_t>(mbi.RegionSize);
		nextRegion = regionEnd;

		if (regionBase >= maxAddress) break;
		if (mbi.State != MEM_COMMIT) continue;
		if (!IsReadableProtect(mbi.Protect)) continue;

		// 如果区域末尾超过 maxAddress，裁剪读取长度
		SIZE_T toRead = mbi.RegionSize;
		if (regionEnd > maxAddress)
			toRead = static_cast<SIZE_T>(maxAddress - regionBase);

		std::vector<uint8_t> buffer;
		buffer.resize(toRead);

		SIZE_T bytesRead = 0;
		if (!::ReadProcessMemory(hProcess, reinterpret_cast<LPCVOID>(regionBase),
			buffer.data(), toRead, &bytesRead) || bytesRead == 0)
		{
			continue;
		}

		FindAllOccurrences(buffer.data(), static_cast<size_t>(bytesRead),
			pat.data(), pat.size(),
			regionBase,
			addresses,
			maxCount);
	}

	::CloseHandle(hProcess);
	return addresses;
}

JUNUO_END_NAMESPACE
JUNUO_END_NAMESPACE
