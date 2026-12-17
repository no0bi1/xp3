#include <cstdlib>
#include <string>

#include <Windows.h>
#include "utf8_to_utf16.h"

// By ChatGPT
std::wstring utf8_to_utf16(const std::string& utf8)
{
    if (utf8.empty())
        return std::wstring();

    // Calculate the size of the destination buffer
    int size_needed = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
        utf8.data(), static_cast<int>(utf8.size()),
        nullptr, 0);
    if (size_needed == 0)
    {
        MessageBoxW(NULL, L"MultiByteToWideChar failed: invalid UTF-8 or system error.", L"UnitXP Service Pack 3", MB_OK | MB_ICONINFORMATION | MB_SYSTEMMODAL);
        return std::wstring();
    }

    std::wstring utf16(size_needed, 0);

    // Perform the actual conversion
    int result = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
        utf8.data(), static_cast<int>(utf8.size()),
        &utf16[0], size_needed);
    if (result == 0)
    {
        MessageBoxW(NULL, L"MultiByteToWideChar failed during conversion.", L"UnitXP Service Pack 3", MB_OK | MB_ICONINFORMATION | MB_SYSTEMMODAL);
        return std::wstring();
    }

    return utf16;
}
