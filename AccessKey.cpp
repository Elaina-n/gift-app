#include "framework.h"
#include "AccessKey.h"
#include "Config.h"

#include <wincrypt.h>
#include <string>
#include <vector>

#pragma comment(lib, "advapi32.lib")   // CryptoAPI: CryptAcquireContextW 等

// 访问密钥实现。默认密钥写死在代码里；配置里只存 SHA-256 哈希，
// 打开 config.ini 看不到明文。旧版留下的明文 accessKey 行会自动迁移成哈希。
// 只保护敏感命令，普通命令不校验。

namespace
{
    // 内置默认密钥。改这里 = 改所有新装的密钥；已经用 key 改过的用户不受影响。
    const wchar_t* const kDefaultKey = L"gift2026";

    const wchar_t* const kSection     = L"ui";
    const wchar_t* const kHashKey     = L"accessKeyHash";   // 新：只存哈希
    const wchar_t* const kOldPlainKey = L"accessKey";       // 旧：明文，读到就迁移并删掉

    // UTF-8 → SHA-256 → 64 位小写十六进制。
    // 密钥按 UTF-8 编码，中文/特殊字符也能正确校验。
    std::wstring Sha256Hex(const std::wstring& text)
    {
        int utf8Len = WideCharToMultiByte(CP_UTF8, 0, text.c_str(),
                                          static_cast<int>(text.size()),
                                          nullptr, 0, nullptr, nullptr);
        if (utf8Len <= 0)
        {
            return L"";
        }
        std::vector<char> utf8(static_cast<size_t>(utf8Len));
        WideCharToMultiByte(CP_UTF8, 0, text.c_str(), static_cast<int>(text.size()),
                            utf8.data(), utf8Len, nullptr, nullptr);

        HCRYPTPROV prov = 0;
        if (!CryptAcquireContextW(&prov, nullptr, nullptr, PROV_RSA_AES, CRYPT_VERIFYCONTEXT)
            && !CryptAcquireContextW(&prov, nullptr, nullptr, 0, CRYPT_VERIFYCONTEXT))
        {
            return L"";
        }

        HCRYPTHASH hash = 0;
        bool ok = CryptCreateHash(prov, CALG_SHA_256, 0, 0, &hash) != FALSE;
        if (ok)
        {
            ok = CryptHashData(hash, reinterpret_cast<const BYTE*>(utf8.data()),
                               static_cast<DWORD>(utf8.size()), 0) != FALSE;
        }
        BYTE digest[32] = {};
        DWORD digestLen = sizeof(digest);
        if (ok)
        {
            ok = CryptGetHashParam(hash, HP_HASHVAL, digest, &digestLen, 0) != FALSE;
        }
        if (hash != 0)
        {
            CryptDestroyHash(hash);
        }
        CryptReleaseContext(prov, 0);
        if (!ok)
        {
            return L"";
        }

        static const wchar_t kHex[] = L"0123456789abcdef";
        std::wstring out;
        out.reserve(64);
        for (int i = 0; i < 32; ++i)
        {
            out += kHex[digest[i] >> 4];
            out += kHex[digest[i] & 0x0F];
        }
        return out;
    }

    std::wstring ReadIni(const wchar_t* name)
    {
        const std::wstring path = ConfigFilePath();
        if (path.empty() || path[0] == L'（')   // ConfigFilePath 拿不到路径时返回提示文字
        {
            return L"";
        }
        wchar_t buf[256] = L"";
        GetPrivateProfileStringW(kSection, name, L"",
                                 buf, _countof(buf), path.c_str());
        return std::wstring(buf);
    }

    void WriteIni(const wchar_t* name, const wchar_t* value)
    {
        const std::wstring path = ConfigFilePath();
        if (path.empty() || path[0] == L'（')
        {
            return;
        }
        // value == nullptr 会让 ini 里那一行被删掉
        WritePrivateProfileStringW(kSection, name, value, path.c_str());
    }

    // 读到旧明文行 → 算出哈希写进新键、删掉明文，之后一律走哈希。
    // 返回当前存的哈希（可能是刚迁移来的）。
    std::wstring MigrateOldPlain()
    {
        std::wstring hash = ReadIni(kHashKey);
        const std::wstring plain = ReadIni(kOldPlainKey);
        if (!plain.empty())
        {
            if (hash.empty())
            {
                hash = Sha256Hex(plain);
            }
            WriteIni(kOldPlainKey, nullptr);            // 删掉明文行
            if (!hash.empty())
            {
                WriteIni(kHashKey, hash.c_str());
            }
        }
        return hash;
    }
}

std::wstring CurrentKeyHash()
{
    const std::wstring hash = MigrateOldPlain();
    return hash.empty() ? Sha256Hex(kDefaultKey) : hash;
}

bool IsAccessKeyValid(const std::wstring& input)
{
    if (input.empty())
    {
        return false;
    }
    const std::wstring inputHash = Sha256Hex(input);
    return !inputHash.empty() && inputHash == CurrentKeyHash();
}

bool IsAccessKeyCustomized()
{
    return !MigrateOldPlain().empty();
}

void SaveAccessKey(const std::wstring& value)
{
    if (value.empty())
    {
        // 恢复默认：两个键都删掉，CurrentKeyHash 会退回默认密钥的哈希
        WriteIni(kHashKey, nullptr);
        WriteIni(kOldPlainKey, nullptr);
        return;
    }
    const std::wstring hash = Sha256Hex(value);
    if (hash.empty())
    {
        return;
    }
    WriteIni(kHashKey, hash.c_str());
    WriteIni(kOldPlainKey, nullptr);   // 顺手清掉可能残留的旧明文
}
