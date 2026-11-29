#include "csi.h"
#include <strsafe.h>

std::vector<CustomSticker> g_stickers;
std::vector<CustomStickerCategory> g_categories;

static const int MAX_FOLDER_DEPTH = 16;
static const DWORD MAX_PNG_BYTES = 50 * 1024 * 1024;
static const DWORD MAX_REGISTRY_BYTES = 4 * 1024 * 1024;

// =====================================================
// Folder scan
// =====================================================

static bool HasPngExtension(const std::wstring& name)
{
    return name.size() > 4 && CompareNoCase(name.substr(name.size() - 4), L".png") == 0;
}

// Signature plus a non-zero IHDR size; the real decode happens later.
static bool LooksLikePng(const std::vector<unsigned char>& bytes)
{
    static const unsigned char signature[8] = { 0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n' };

    return bytes.size() >= 24 && memcmp(bytes.data(), signature, 8) == 0 &&
        (bytes[16] | bytes[17] | bytes[18] | bytes[19]) != 0 &&
        (bytes[20] | bytes[21] | bytes[22] | bytes[23]) != 0;
}

static int EnsureCategory(const std::wstring& name)
{
    std::wstring key = LowerAscii(name);

    for (size_t i = 0; i < g_categories.size(); ++i)
    {
        if (g_categories[i].key == key)
            return (int)i;
    }

    CustomStickerCategory category;
    size_t slash = name.find_last_of(L'/');
    category.name = name;
    category.displayName = slash == std::wstring::npos ? name : name.substr(slash + 1);
    category.key = key;
    g_categories.push_back(std::move(category));
    return (int)g_categories.size() - 1;
}

// Every folder with PNGs directly inside becomes one category. Parents never
// include the stickers of their subfolders.
static int LoadPngsFromDirectory(const std::wstring& directory, const std::wstring& categoryName)
{
    WIN32_FIND_DATAW data;
    HANDLE find = FindFirstFileW(JoinPath(directory, L"*").c_str(), &data);

    if (find == INVALID_HANDLE_VALUE)
        return 0;

    std::vector<CustomSticker> found;

    do
    {
        std::wstring fileName = data.cFileName;

        if ((data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || !HasPngExtension(fileName))
            continue;

        std::wstring path = JoinPath(directory, fileName);
        CustomSticker sticker;
        sticker.id = fileName.substr(0, fileName.size() - 4);

        if (!ReadFileBytes(path, sticker.bytes, MAX_PNG_BYTES))
        {
            Logf("[!] Failed to read PNG: %s", ToUtf8(path).c_str());
            continue;
        }

        if (!LooksLikePng(sticker.bytes))
        {
            Logf("[!] Ignored invalid PNG: %s", ToUtf8(path).c_str());
            continue;
        }

        found.push_back(std::move(sticker));

    } while (FindNextFileW(find, &data));

    FindClose(find);

    if (found.empty())
        return 0;

    int category = EnsureCategory(categoryName);

    for (CustomSticker& sticker : found)
    {
        sticker.category = category;
        g_stickers.push_back(std::move(sticker));
    }

    return (int)found.size();
}

static void LoadCategoryFolders(const std::wstring& directory, const std::wstring& relativePath, int depth)
{
    WIN32_FIND_DATAW data;
    HANDLE find = FindFirstFileW(JoinPath(directory, L"*").c_str(), &data);

    if (find == INVALID_HANDLE_VALUE)
        return;

    std::vector<std::wstring> folders;

    do
    {
        if (!(data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ||
            wcscmp(data.cFileName, L".") == 0 || wcscmp(data.cFileName, L"..") == 0)
            continue;

        // Junctions and symlinks could loop back into the tree.
        if (data.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)
        {
            Logf("[!] Skipped linked folder: %s", ToUtf8(JoinPath(directory, data.cFileName)).c_str());
            continue;
        }

        folders.push_back(data.cFileName);

    } while (FindNextFileW(find, &data));

    FindClose(find);

    if (depth > MAX_FOLDER_DEPTH)
    {
        if (!folders.empty())
            Logf("[!] Folder depth limit reached, subfolders ignored: %s", ToUtf8(directory).c_str());
        return;
    }

    SortList(folders, [](const std::wstring& a, const std::wstring& b) { return CompareNoCase(a, b) < 0; });

    for (const std::wstring& folder : folders)
    {
        std::wstring path = JoinPath(directory, folder);
        std::wstring category = relativePath.empty() ? folder : relativePath + L'/' + folder;

        // A top-level "Custom" folder would merge into the root category and
        // clash with root PNGs of the same name; its subfolders are still fine.
        if (relativePath.empty() && CompareNoCase(folder, CSI_ROOT_CATEGORY) == 0)
            Logf("[!] PNGs in folder '%s' skipped: the name is reserved for root-level stickers.", ToUtf8(folder).c_str());
        else
            LoadPngsFromDirectory(path, category);

        LoadCategoryFolders(path, category, depth + 1);
    }
}

// "/" sorts before every other character, so a parent always sits directly
// in front of its subfolders ("logos", "logos/red", "logos-alt").
static bool CategoryPathLess(const std::wstring& a, const std::wstring& b)
{
    size_t count = a.size() < b.size() ? a.size() : b.size();

    for (size_t i = 0; i < count; ++i)
    {
        wchar_t ca = a[i] == L'/' ? 0 : a[i];
        wchar_t cb = b[i] == L'/' ? 0 : b[i];

        if (ca != cb)
            return ca < cb;
    }

    return a.size() < b.size();
}

static std::wstring MakeStableId(const std::wstring& category, const std::wstring& id)
{
    std::wstring stable = category + L'/' + id;

    for (wchar_t& c : stable)
    {
        if (c == L'\r' || c == L'\n' || c == L'=')
            c = L'_';
    }

    // The registry parser trims each id, so trim here as well.
    size_t first = stable.find_first_not_of(L" \t");
    size_t last = stable.find_last_not_of(L" \t");
    return first == std::wstring::npos ? std::wstring() : stable.substr(first, last - first + 1);
}

void LoadStickerFiles()
{
    g_stickers.clear();
    g_categories.clear();

    Logf("[*] Folder: %s", ToUtf8(g_addonDir).c_str());

    int rootCount = LoadPngsFromDirectory(g_addonDir, CSI_ROOT_CATEGORY);
    LoadCategoryFolders(g_addonDir, std::wstring(), 1);

    // Root first, then by path; stickers follow their category order.
    std::vector<int> order(g_categories.size());
    for (size_t i = 0; i < order.size(); ++i)
        order[i] = (int)i;

    const std::wstring rootKey = LowerAscii(CSI_ROOT_CATEGORY);

    SortList(order, [&rootKey](int a, int b)
    {
        bool aRoot = g_categories[a].key == rootKey;
        bool bRoot = g_categories[b].key == rootKey;
        return aRoot != bRoot ? aRoot : CategoryPathLess(g_categories[a].key, g_categories[b].key);
    });

    std::vector<CustomStickerCategory> sorted;
    std::vector<int> newIndex(order.size());

    for (size_t i = 0; i < order.size(); ++i)
    {
        newIndex[order[i]] = (int)i;
        sorted.push_back(std::move(g_categories[order[i]]));
    }

    g_categories.swap(sorted);

    for (CustomSticker& sticker : g_stickers)
    {
        sticker.category = newIndex[sticker.category];
        sticker.stableId = MakeStableId(g_categories[sticker.category].name, sticker.id);
    }

    SortList(g_stickers, [](const CustomSticker& a, const CustomSticker& b)
    {
        return a.category != b.category ? a.category < b.category : CompareNoCase(a.id, b.id) < 0;
    });

    Logf("[+] Stickers: %u in %u categories (root: %d)",
        (unsigned)g_stickers.size(), (unsigned)g_categories.size(), rootCount);
}

// =====================================================
// Registry
// =====================================================
// StickerRegistry.txt maps "category/id" to the index stored in saves. Entries
// of deleted stickers stay reserved, so old saves never point at another sticker.

struct RegistryEntry
{
    std::wstring id;
    int index;
};

static std::wstring TrimSpaces(const std::wstring& text)
{
    size_t first = text.find_first_not_of(L" \t");
    size_t last = text.find_last_not_of(L" \t");
    return first == std::wstring::npos ? std::wstring() : text.substr(first, last - first + 1);
}

// Category part of an entry; legacy root entries have no "/".
static std::wstring EntryCategory(const std::wstring& id)
{
    size_t slash = id.find_last_of(L'/');
    return slash == std::wstring::npos ? std::wstring() : id.substr(0, slash);
}

// Returns false if the file does not exist. Older builds wrote ANSI.
static bool ReadRegistry(const std::wstring& path, std::vector<RegistryEntry>& entries, bool& migrated)
{
    std::vector<unsigned char> raw;
    if (!ReadFileBytes(path, raw, MAX_REGISTRY_BYTES))
        return false;

    const char* text = (const char*)raw.data();
    size_t size = raw.size();
    size_t pos = 0;

    while (pos < size)
    {
        size_t end = pos;
        while (end < size && text[end] != '\n')
            ++end;

        size_t lineEnd = (end > pos && text[end - 1] == '\r') ? end - 1 : end;
        size_t eq = pos;
        while (eq < lineEnd && text[eq] != '=')
            ++eq;

        if (eq < lineEnd)
        {
            // Digits before "=", ignoring spaces and a possible BOM.
            int index = 0;
            bool negative = false;
            bool hasDigit = false;

            for (size_t i = pos; i < eq; ++i)
            {
                if (text[i] == '-')
                    negative = true;
                else if (text[i] >= '0' && text[i] <= '9')
                {
                    index = index * 10 + (text[i] - '0');
                    hasDigit = true;
                }
            }

            std::wstring id;
            if (DecodeText(text + eq + 1, (int)(lineEnd - eq - 1), id))
                migrated = true;

            id = TrimSpaces(id);

            if (hasDigit && !id.empty())
                entries.push_back({ id, negative ? -index : index });
        }

        pos = end + 1;
    }

    return true;
}

static void WriteRegistry(const std::wstring& path, std::vector<RegistryEntry>& entries)
{
    // Grouped by category, then by index, so the file stays readable.
    SortList(entries, [](const RegistryEntry& a, const RegistryEntry& b)
    {
        int byCategory = CompareNoCase(EntryCategory(a.id), EntryCategory(b.id));
        return byCategory != 0 ? byCategory < 0 : a.index < b.index;
    });

    std::string out;

    for (const RegistryEntry& entry : entries)
    {
        char index[16];
        StringCchPrintfA(index, ARRAYSIZE(index), "%03d = ", entry.index);
        out += index;
        out += ToUtf8(entry.id);
        out += "\r\n";
    }

    if (WriteFileBytes(path, out))
        Logf("[*] Sticker registry saved: %u entries", (unsigned)entries.size());
    else
        Logf("[!] Could not write StickerRegistry.txt");
}

// Indices are per category, like the stock groups: the picker places stickers
// by index, so a global counter would leave empty slots.
static int NextIndexFor(const std::vector<RegistryEntry>& entries, const CustomSticker& sticker, bool isRoot)
{
    std::wstring category = EntryCategory(sticker.stableId);
    int maxIndex = -1;

    for (const RegistryEntry& entry : entries)
    {
        bool legacyRoot = isRoot && entry.id.find(L'/') == std::wstring::npos;

        if ((legacyRoot || EntryCategory(entry.id) == category) && entry.index > maxIndex)
            maxIndex = entry.index;
    }

    return maxIndex + 1;
}

void AssignStableIndices()
{
    const std::wstring path = JoinPath(g_addonDir, L"StickerRegistry.txt");
    const std::wstring rootKey = LowerAscii(CSI_ROOT_CATEGORY);

    std::vector<RegistryEntry> entries;
    bool migrated = false;
    bool existed = ReadRegistry(path, entries, migrated);
    bool dirty = migrated || !existed;

    for (CustomSticker& sticker : g_stickers)
    {
        bool isRoot = g_categories[sticker.category].key == rootKey;
        int index = -1;
        bool byStableId = false;

        for (const RegistryEntry& entry : entries)
        {
            if (entry.id == sticker.stableId)
            {
                index = entry.index;
                byStableId = true;
                break;
            }

            // Old builds stored root stickers by file name only.
            if (isRoot && entry.id == sticker.id)
                index = entry.index;
        }

        if (index < 0)
            index = NextIndexFor(entries, sticker, isRoot);

        if (!byStableId)
        {
            entries.push_back({ sticker.stableId, index });
            dirty = true;
        }

        sticker.gameIndex = index;
    }

    if (dirty)
        WriteRegistry(path, entries);
}
