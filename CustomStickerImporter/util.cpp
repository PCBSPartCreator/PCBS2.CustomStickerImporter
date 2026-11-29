#include "csi.h"
#include <strsafe.h>
#include <cstdarg>

// =====================================================
// Log
// =====================================================

static HANDLE g_logFile = INVALID_HANDLE_VALUE;
static SRWLOCK g_logLock = SRWLOCK_INIT;

void OpenLog()
{
    std::wstring path = JoinPath(g_addonDir, L"CustomStickerImporter.log");
    g_logFile = CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr,
        CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
}

void CloseLog()
{
    if (g_logFile != INVALID_HANDLE_VALUE)
        CloseHandle(g_logFile);

    g_logFile = INVALID_HANDLE_VALUE;
}

// Lines longer than the buffer are cut; the message stays readable.
void Logf(const char* format, ...)
{
    if (g_logFile == INVALID_HANDLE_VALUE)
        return;

    char line[1024];
    va_list args;
    va_start(args, format);
    StringCchVPrintfA(line, sizeof(line) - 2, format, args);
    va_end(args);

    size_t length = strlen(line);
    line[length++] = '\r';
    line[length++] = '\n';

    DWORD written = 0;
    AcquireSRWLockExclusive(&g_logLock);
    WriteFile(g_logFile, line, (DWORD)length, &written, nullptr);
    ReleaseSRWLockExclusive(&g_logLock);
}

// =====================================================
// Text
// =====================================================

std::string ToUtf8(const std::wstring& text)
{
    int length = WideCharToMultiByte(CP_UTF8, 0, text.data(), (int)text.size(), nullptr, 0, nullptr, nullptr);
    std::string out(length > 0 ? (size_t)length : 0, '\0');

    if (length > 0)
        WideCharToMultiByte(CP_UTF8, 0, text.data(), (int)text.size(), &out[0], length, nullptr, nullptr);

    return out;
}

static std::wstring Decode(UINT codePage, DWORD flags, const char* text, int length)
{
    int wideLength = length > 0 ? MultiByteToWideChar(codePage, flags, text, length, nullptr, 0) : 0;
    std::wstring out(wideLength > 0 ? (size_t)wideLength : 0, L'\0');

    if (wideLength > 0)
        MultiByteToWideChar(codePage, flags, text, length, &out[0], wideLength);

    return out;
}

std::wstring FromUtf8(const char* text, int length)
{
    return Decode(CP_UTF8, 0, text, length);
}

bool DecodeText(const char* text, int length, std::wstring& out)
{
    if (length <= 0 || MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text, length, nullptr, 0) > 0)
    {
        out = FromUtf8(text, length);
        return false;
    }

    out = Decode(CP_ACP, 0, text, length);
    return true;
}

std::wstring LowerAscii(std::wstring text)
{
    for (wchar_t& c : text)
    {
        if (c >= L'A' && c <= L'Z')
            c += L'a' - L'A';
    }

    return text;
}

// Ordinal compare with ASCII letters folded, matching LowerAscii.
int CompareNoCase(const std::wstring& a, const std::wstring& b)
{
    size_t count = a.size() < b.size() ? a.size() : b.size();

    for (size_t i = 0; i < count; ++i)
    {
        wchar_t ca = (a[i] >= L'A' && a[i] <= L'Z') ? a[i] + (L'a' - L'A') : a[i];
        wchar_t cb = (b[i] >= L'A' && b[i] <= L'Z') ? b[i] + (L'a' - L'A') : b[i];

        if (ca != cb)
            return ca < cb ? -1 : 1;
    }

    return a.size() == b.size() ? 0 : (a.size() < b.size() ? -1 : 1);
}

// =====================================================
// Files
// =====================================================

std::wstring JoinPath(const std::wstring& a, const std::wstring& b)
{
    if (a.empty() || a.back() == L'\\' || a.back() == L'/')
        return a + b;

    return a + L'\\' + b;
}

std::wstring GetModuleDirectory()
{
    std::wstring path(32768, L'\0');
    DWORD length = GetModuleFileNameW(g_module, &path[0], (DWORD)path.size());

    if (length == 0 || length >= path.size())
        return std::wstring();

    path.resize(length);
    size_t slash = path.find_last_of(L"\\/");
    return slash == std::wstring::npos ? std::wstring() : path.substr(0, slash);
}

bool ReadFileBytes(const std::wstring& path, std::vector<unsigned char>& out, DWORD maxBytes)
{
    out.clear();

    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
        OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);

    if (file == INVALID_HANDLE_VALUE)
        return false;

    LARGE_INTEGER size;
    DWORD read = 0;
    bool ok = GetFileSizeEx(file, &size) && size.QuadPart > 0 && size.QuadPart <= maxBytes;

    if (ok)
    {
        out.resize((size_t)size.QuadPart);
        ok = ReadFile(file, out.data(), (DWORD)out.size(), &read, nullptr) && read == out.size();
    }

    CloseHandle(file);

    if (!ok)
        out.clear();

    return ok;
}

bool WriteFileBytes(const std::wstring& path, const std::string& data)
{
    HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr,
        CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);

    if (file == INVALID_HANDLE_VALUE)
        return false;

    DWORD written = 0;
    bool ok = WriteFile(file, data.data(), (DWORD)data.size(), &written, nullptr) && written == data.size();
    CloseHandle(file);
    return ok;
}
