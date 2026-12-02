#include "junuobase/core.h"

#include "detail/win.h"

#include <sddl.h>

#include <string>

namespace junuo::base::ipc
{
struct LocalSecurity::Impl
{
	PSECURITY_DESCRIPTOR descriptor = nullptr;
	SECURITY_ATTRIBUTES attributes = {};
	bool valid = false;
};

LocalSecurity::LocalSecurity() : m_impl(std::make_unique<Impl>())
{
	HANDLE rawToken = nullptr;
	if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &rawToken))
		return;
	detail::UniqueHandle token(rawToken);

	DWORD size = 0;
	GetTokenInformation(token.get(), TokenUser, nullptr, 0, &size);
	if (size == 0)
		return;
	std::string buffer(size, '\0');
	if (!GetTokenInformation(token.get(), TokenUser, buffer.data(), size, &size))
		return;
	const auto* user = reinterpret_cast<const TOKEN_USER*>(buffer.data());
	LPWSTR rawSid = nullptr;
	if (!ConvertSidToStringSidW(user->User.Sid, &rawSid))
		return;
	std::wstring sid(rawSid);
	LocalFree(rawSid);

	const std::wstring sddl = L"D:(A;;GA;;;SY)(A;;GA;;;" + sid + L")S:(ML;;NWNR;;;ME)";
	if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(sddl.c_str(), SDDL_REVISION_1, &m_impl->descriptor, nullptr))
		return;
	m_impl->attributes.nLength = sizeof(SECURITY_ATTRIBUTES);
	m_impl->attributes.lpSecurityDescriptor = m_impl->descriptor;
	m_impl->attributes.bInheritHandle = FALSE;
	m_impl->valid = true;
}

LocalSecurity::~LocalSecurity()
{
	if (m_impl->descriptor != nullptr)
		LocalFree(m_impl->descriptor);
}

bool LocalSecurity::valid() const
{
	return m_impl->valid;
}

SECURITY_ATTRIBUTES* LocalSecurity::attributes()
{
	return m_impl->valid ? &m_impl->attributes : nullptr;
}
}