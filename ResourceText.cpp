#include "framework.h"
#include "ResourceText.h"

#include <vector>

namespace
{
    std::wstring DecodeText(const BYTE* data, DWORD size)
    {
        if (data == nullptr || size == 0)
        {
            return {};
        }

        // 记事本另存为“Unicode”就是这种
        if (size >= 2 && data[0] == 0xFF && data[1] == 0xFE)
        {
            return std::wstring(reinterpret_cast<const wchar_t*>(data + 2),
                                (size - 2) / sizeof(wchar_t));
        }

        const bool hasUtf8Bom = (size >= 3 && data[0] == 0xEF && data[1] == 0xBB && data[2] == 0xBF);
        if (hasUtf8Bom)
        {
            data += 3;
            size -= 3;
        }

        const char* bytes = reinterpret_cast<const char*>(data);
        const int length = static_cast<int>(size);

        auto fromCodePage = [bytes, length](UINT codePage, DWORD flags) -> std::wstring
        {
            int need = MultiByteToWideChar(codePage, flags, bytes, length, nullptr, 0);
            if (need <= 0)
            {
                return {};
            }
            std::wstring text(static_cast<size_t>(need), L'\0');
            MultiByteToWideChar(codePage, flags, bytes, length, text.data(), need);
            return text;
        };

        std::wstring text = fromCodePage(CP_UTF8, MB_ERR_INVALID_CHARS);
        if (text.empty() && !hasUtf8Bom)
        {
            text = fromCodePage(CP_ACP, 0);     // 不是合法 UTF-8，就按本机 ANSI
        }
        return text;
    }
}

bool LoadResourceText(HINSTANCE hInstance, int resId, std::wstring& outText)
{
    outText.clear();

    HRSRC hRes = FindResourceW(hInstance, MAKEINTRESOURCEW(resId), RT_RCDATA);
    if (hRes == nullptr)
    {
        return false;
    }

    HGLOBAL hMem = LoadResource(hInstance, hRes);
    if (hMem == nullptr)
    {
        return false;
    }

    const BYTE* data = static_cast<const BYTE*>(LockResource(hMem));
    const DWORD size = SizeofResource(hInstance, hRes);
    if (data == nullptr || size == 0)
    {
        return false;
    }

    outText = DecodeText(data, size);
    return !outText.empty();
}

bool LoadFileText(const wchar_t* path, std::wstring& outText)
{
    outText.clear();
    if (path == nullptr || path[0] == L'\0')
    {
        return false;
    }

    HANDLE hFile = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr,
                               OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hFile == INVALID_HANDLE_VALUE)
    {
        return false;
    }

    // 寄语用不着大文件，顺手挡住误填成一个几 GB 的路径
    const DWORD size = GetFileSize(hFile, nullptr);
    if (size == INVALID_FILE_SIZE || size == 0 || size > 1024 * 1024)
    {
        CloseHandle(hFile);
        return false;
    }

    std::vector<BYTE> buffer(size);
    DWORD read = 0;
    const bool ok = ReadFile(hFile, buffer.data(), size, &read, nullptr) != FALSE;
    CloseHandle(hFile);
    if (!ok || read == 0)
    {
        return false;
    }

    outText = DecodeText(buffer.data(), read);
    return !outText.empty();
}

std::wstring ToCrlf(const std::wstring& text)
{
    std::wstring out;
    out.reserve(text.size() + 16);

    for (size_t i = 0; i < text.size(); ++i)
    {
        const wchar_t ch = text[i];
        if (ch == L'\r')
        {
            out.push_back(L'\r');
            out.push_back(L'\n');
            if (i + 1 < text.size() && text[i + 1] == L'\n')
            {
                ++i;        // 原文件就是 \r\n，别写成两个换行
            }
        }
        else if (ch == L'\n')
        {
            out.push_back(L'\r');
            out.push_back(L'\n');
        }
        else
        {
            out.push_back(ch);
        }
    }
    return out;
}
