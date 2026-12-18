// SPDX-License-Identifier: MIT
#include "platform/ProcessIdentity.h"

#include <windows.h>
#include <atlbase.h>
#include <cstddef>
#include <sddl.h>

namespace process
{
std::optional<bool> IsElevated() noexcept
{
    ATL::CHandle token;
    TOKEN_ELEVATION elevation{};
    DWORD size = 0;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token.m_h) ||
        !GetTokenInformation(token, TokenElevation, &elevation, sizeof(elevation), &size))
    {
        return {};
    }

    return elevation.TokenIsElevated != 0;
}

std::wstring UserSid()
{
    ATL::CHandle token;
    alignas(TOKEN_USER) std::byte buffer[sizeof(TOKEN_USER) + SECURITY_MAX_SID_SIZE]{};
    DWORD size = 0;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token.m_h) ||
        !GetTokenInformation(token, TokenUser, buffer, sizeof(buffer), &size))
    {
        return {};
    }

    wchar_t* text = nullptr;
    if (!ConvertSidToStringSidW(reinterpret_cast<TOKEN_USER*>(buffer)->User.Sid, &text))
    {
        return {};
    }

    std::wstring sid(text);
    LocalFree(text);

    return sid;
}

std::wstring ExecutablePath()
{
    std::wstring path(32768, L'\0');
    const DWORD capacity = static_cast<DWORD>(path.size());
    const DWORD length = GetModuleFileNameW(nullptr, path.data(), capacity);
    if (length == 0 || length == capacity)
    {
        return {};
    }
    path.resize(length);

    return path;
}
}
