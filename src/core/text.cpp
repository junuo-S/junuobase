#include "junuobase/core.h"

#include <windows.h>

#include <cstdint>
#include <vector>

namespace junuo::base::text
{
namespace
{
std::wstring ConvertMultiByte(std::string_view input, UINT codePage)
{
	if (input.empty())
		return std::wstring();
	const int length = MultiByteToWideChar(codePage, 0, input.data(), static_cast<int>(input.size()), nullptr, 0);
	if (length <= 0)
		return std::wstring();
	std::wstring result(static_cast<std::size_t>(length), L'\0');
	MultiByteToWideChar(codePage, 0, input.data(), static_cast<int>(input.size()), result.data(), length);
	return result;
}

std::string ConvertWide(std::wstring_view input, UINT codePage)
{
	if (input.empty())
		return std::string();
	const int length = WideCharToMultiByte(codePage, 0, input.data(), static_cast<int>(input.size()), nullptr, 0, nullptr, nullptr);
	if (length <= 0)
		return std::string();
	std::string result(static_cast<std::size_t>(length), '\0');
	WideCharToMultiByte(codePage, 0, input.data(), static_cast<int>(input.size()), result.data(), length, nullptr, nullptr);
	return result;
}

int HexValue(char character)
{
	if (character >= '0' && character <= '9')
		return character - '0';
	if (character >= 'a' && character <= 'f')
		return character - 'a' + 10;
	if (character >= 'A' && character <= 'F')
		return character - 'A' + 10;
	return -1;
}
}

std::wstring Utf8ToWide(std::string_view utf8)
{
	return ConvertMultiByte(utf8, CP_UTF8);
}

std::string WideToUtf8(std::wstring_view wide)
{
	return ConvertWide(wide, CP_UTF8);
}

std::wstring AnsiToWide(std::string_view ansi)
{
	return ConvertMultiByte(ansi, CP_ACP);
}

std::string WideToAnsi(std::wstring_view wide)
{
	return ConvertWide(wide, CP_ACP);
}

std::string AnsiToUtf8(std::string_view ansi)
{
	return WideToUtf8(AnsiToWide(ansi));
}

std::string Utf8ToAnsi(std::string_view utf8)
{
	return WideToAnsi(Utf8ToWide(utf8));
}

std::string ToHex(std::span<const std::uint8_t> bytes, bool upper)
{
	static constexpr char lowerDigits[] = "0123456789abcdef";
	static constexpr char upperDigits[] = "0123456789ABCDEF";
	const char* digits = upper ? upperDigits : lowerDigits;
	std::string result;
	result.resize(bytes.size() * 2);
	for (std::size_t index = 0; index < bytes.size(); ++index)
	{
		result[index * 2] = digits[bytes[index] >> 4];
		result[index * 2 + 1] = digits[bytes[index] & 0x0F];
	}
	return result;
}

std::string ToHex(std::uint64_t value, int minDigits, bool upper)
{
	static constexpr char lowerDigits[] = "0123456789abcdef";
	static constexpr char upperDigits[] = "0123456789ABCDEF";
	const char* digits = upper ? upperDigits : lowerDigits;
	std::string reversed;
	do
	{
		reversed.push_back(digits[value & 0x0F]);
		value >>= 4;
	} while (value != 0);
	while (static_cast<int>(reversed.size()) < minDigits)
		reversed.push_back('0');
	return std::string(reversed.rbegin(), reversed.rend());
}

std::vector<std::uint8_t> FromHex(std::string_view hex, bool* ok)
{
	std::vector<std::uint8_t> bytes;
	if (hex.size() % 2 != 0)
	{
		if (ok != nullptr)
			*ok = false;
		return bytes;
	}
	bytes.reserve(hex.size() / 2);
	for (std::size_t index = 0; index < hex.size(); index += 2)
	{
		const int high = HexValue(hex[index]);
		const int low = HexValue(hex[index + 1]);
		if (high < 0 || low < 0)
		{
			bytes.clear();
			if (ok != nullptr)
				*ok = false;
			return bytes;
		}
		bytes.push_back(static_cast<std::uint8_t>((high << 4) | low));
	}
	if (ok != nullptr)
		*ok = true;
	return bytes;
}
}