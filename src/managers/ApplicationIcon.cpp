#include "ApplicationIcon.hpp"
#ifdef _WIN32
#include <windows.h>
#include <wincred.h>
#include <winhttp.h>
#include <wincrypt.h>
#include <memory>
#include <cmath>

#pragma comment(lib, "winhttp.lib")
#pragma comment(lib, "crypt32.lib")
#pragma comment(lib, "advapi32.lib")

namespace {
    using Handle = std::unique_ptr<void, decltype(&WinHttpCloseHandle)>;
    struct TokenHeader {
        std::wstring value = L"Authorization: Bot ";
        ~TokenHeader() { SecureZeroMemory(value.data(), value.size() * sizeof(wchar_t)); }
    };
}

// Keep the authorization header out of Geode's global web request events.
IconUpdate updateApplicationIcon(std::string const& id, std::vector<unsigned char> const& png) {
    if (png.empty() || png.size() > 8 * 1024 * 1024 || id.size() < 17 || id.size() > 20 ||
        id.find_first_not_of("0123456789") != id.npos) return {};
    auto target = "GDDiscordIcon/" + id;
    PCREDENTIALA cred = nullptr;
    if (!CredReadA(target.c_str(), CRED_TYPE_GENERIC, 0, &cred)) return {401, 600};
    TokenHeader auth;
    for (DWORD i = 0; i < cred->CredentialBlobSize; ++i) {
        auto c = cred->CredentialBlob[i];
        if (c < 33 || c > 126) break;
        auth.value.push_back(c);
    }
    SecureZeroMemory(cred->CredentialBlob, cred->CredentialBlobSize);
    CredFree(cred);

    DWORD size = 0;
    constexpr DWORD flags = CRYPT_STRING_BASE64 | CRYPT_STRING_NOCRLF;
    if (!CryptBinaryToStringA(png.data(), DWORD(png.size()), flags, nullptr, &size)) return {};
    std::string base64(size, '\0');
    if (!CryptBinaryToStringA(png.data(), DWORD(png.size()), flags, base64.data(), &size)) return {};
    base64.resize(size);
    std::string body = "{\"icon\":\"data:image/png;base64," + base64 + "\"}";

    Handle session(WinHttpOpen(L"DiscordBot (https://github.com/NITROBOZO/discordrpc2, 5.0.7)",
        WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0), WinHttpCloseHandle);
    if (!session) return {};
    WinHttpSetTimeouts(session.get(), 5000, 5000, 10000, 15000);
    Handle connection(WinHttpConnect(session.get(), L"discord.com", INTERNET_DEFAULT_HTTPS_PORT, 0), WinHttpCloseHandle);
    if (!connection) return {};
    Handle req(WinHttpOpenRequest(connection.get(), L"PATCH", L"/api/v10/applications/@me",
        nullptr, nullptr, nullptr, WINHTTP_FLAG_SECURE), WinHttpCloseHandle);
    if (!req) return {};
    DWORD redirects = WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
    if (!WinHttpSetOption(req.get(), WINHTTP_OPTION_REDIRECT_POLICY, &redirects, sizeof(redirects)) ||
        !WinHttpAddRequestHeaders(req.get(), auth.value.c_str(), -1L, WINHTTP_ADDREQ_FLAG_ADD) ||
        !WinHttpSendRequest(req.get(), L"Content-Type: application/json", -1L, body.data(),
            DWORD(body.size()), DWORD(body.size()), 0) || !WinHttpReceiveResponse(req.get(), nullptr)) return {};

    DWORD status = 0, length = sizeof(status);
    if (!WinHttpQueryHeaders(req.get(), WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
        nullptr, &status, &length, nullptr)) return {};
    auto header = [&](LPCWSTR name) -> double {
        wchar_t value[64]{};
        DWORD bytes = sizeof(value);
        if (!WinHttpQueryHeaders(req.get(), WINHTTP_QUERY_CUSTOM, name, value, &bytes, nullptr)) return -1;
        wchar_t* end = nullptr;
        auto number = std::wcstod(value, &end);
        return end != value && !*end && number >= 0 && number < 2147483647 ? number : -1;
    };
    // A successful request can consume the last slot. Wait for the reset
    // in that case, otherwise let the normal three-second presence tick run.
    if (status == 200 || status == 429) {
        auto remaining = header(L"X-RateLimit-Remaining");
        if (status == 200 && remaining > 0) return {200, 0};
        auto seconds = header(L"Retry-After");
        if (seconds < 0) seconds = header(L"X-RateLimit-Reset-After");
        if (seconds >= 0) return {unsigned(status), unsigned(std::ceil(seconds)) + 1};
        return {unsigned(status), status == 200 ? 10u : 600u};
    }
    return {unsigned(status), 600};
}
#endif
