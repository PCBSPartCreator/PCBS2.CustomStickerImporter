#pragma once

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <string>
#include <vector>
#include <cstdint>
#include <cstring>

#include "il2cpp.h"

// =====================================================
// Data model
// =====================================================

#define CSI_ROOT_CATEGORY      L"Custom"
#define CSI_GROUP_LOC_PREFIX   L"StickerGroupName_"
#define CSI_STICKER_LOC_PREFIX L"StickerName_"

struct CustomSticker
{
    std::wstring id;          // File name without .png; shown in tooltips and used by the search.
    std::wstring stableId;    // "category/id", key in StickerRegistry.txt.
    int category = -1;        // Index into g_categories.
    int gameIndex = -1;       // Index inside its category; saves store group name + this.

    std::vector<unsigned char> bytes;   // PNG file, until decoded
    std::vector<unsigned char> rgba;    // decoded pixels, until uploaded
    int width = 0;
    int height = 0;

    void* texture = nullptr;            // Texture2D, set once pinned
    uintptr_t textureHandle = 0;
    void* managedSticker = nullptr;     // CaseSticker
    void* loadedSticker = nullptr;      // CustomCaseManager.LoadedSticker seeded into the manager cache
    uintptr_t loadedHandle = 0;
    void* nameString = nullptr;         // Managed copy of id, created on first use
    uintptr_t nameHandle = 0;
};

struct CustomStickerCategory
{
    std::wstring name;          // Relative folder path ("Gaming/GTA 5"); saved as the group name.
    std::wstring displayName;   // Last path segment, shown in the picker.
    std::wstring key;           // name in lower case, for sorting and de-duplication
    bool blocked = false;       // Name taken by a stock group; never built or matched.

    void* managedGroup = nullptr;       // CaseStickerGroup
    uintptr_t groupHandle = 0;
    void* sprite = nullptr;             // Group icon, made from the first sticker.
    uintptr_t spriteHandle = 0;
    void* displayString = nullptr;
    uintptr_t displayHandle = 0;
};

extern HMODULE g_module;
extern std::wstring g_addonDir;
extern std::vector<CustomSticker> g_stickers;
extern std::vector<CustomStickerCategory> g_categories;

extern bool g_active;           // While false every detour passes straight through.
extern bool g_hooksInstalled;
extern bool g_groupsBuilt;      // At least one CaseStickerGroup exists.

// =====================================================
// Log and text helpers (util.cpp)
// =====================================================

void OpenLog();
void CloseLog();
void Logf(const char* format, ...);

// Logs only the first time this call site is reached.
#define LOG_ONCE(...) do { static bool logged_ = false; if (!logged_) { logged_ = true; Logf(__VA_ARGS__); } } while (0)

std::string ToUtf8(const std::wstring& text);
std::wstring FromUtf8(const char* text, int length);
// Decodes UTF-8 and falls back to the ANSI code page; returns true on fallback.
bool DecodeText(const char* text, int length, std::wstring& out);

std::wstring JoinPath(const std::wstring& a, const std::wstring& b);
std::wstring GetModuleDirectory();
std::wstring LowerAscii(std::wstring text);
int CompareNoCase(const std::wstring& a, const std::wstring& b);

bool ReadFileBytes(const std::wstring& path, std::vector<unsigned char>& out, DWORD maxBytes);
bool WriteFileBytes(const std::wstring& path, const std::string& data);

// Small insertion sort; the lists here are short and std::sort is large.
template <typename T, typename Less>
void SortList(std::vector<T>& items, Less less)
{
    for (size_t i = 1; i < items.size(); ++i)
    {
        T value = std::move(items[i]);
        size_t j = i;

        for (; j > 0 && less(value, items[j - 1]); --j)
            items[j] = std::move(items[j - 1]);

        items[j] = std::move(value);
    }
}

// =====================================================
// Modules
// =====================================================

// stickers.cpp
void LoadStickerFiles();
void AssignStableIndices();

// textures.cpp
void StartDecoding();
void FinishDecoding();
bool BuildStickerTexture(CustomSticker& sticker);
void BuildStickerTextures();
void PrebuildTick();
void* CreateSpriteFromTexture(void* texture, int width, int height);

// groups.cpp
int FindCategoryByGroupName(void* managedName);
int FindCategoryByGroupObject(void* group);
CustomSticker* FindStickerByGroupAndIndex(void* groupName, int index);
CustomSticker* FindStickerByManagedSticker(void* caseSticker);
void* CachedManagedString(void*& cached, uintptr_t& handle, const std::wstring& value);
void EnsureStickersBuilt();
void EnsureManagerSetup(void* manager);
void EnsureManagerSetupFromSingleton();
bool AppendMissingCustomGroups(void* oldArray, void** outNewArray);
void PatchCustomGroupFallbacks(void* stockGroups);
void PatchCurrentStickerGroupUi(void* caseModUi);
void EnsureScreenshotStickerGroups(void* screenshotMenu);
void FillScreenshotStickerTextures(void* screenshotMenu);
void Activate();
void Deactivate();

// hooks.cpp
bool InstallHooks();
void DisableAllHooks();
bool HookServiceFound();
bool CanRemoveHooks();

// =====================================================
// Fault guard
// =====================================================

void OnFault(const char* where);
int FaultFilter(DWORD code);

// Runs our part of a detour or tick. A fault, e.g. a field that moved after a
// game update, switches the addon off instead of taking the game down.
// No objects with destructors may live in this function (__try rule).
template <typename F>
bool Guarded(const char* where, F&& body)
{
    __try
    {
        body();
        return true;
    }
    __except (FaultFilter(GetExceptionCode()))
    {
        OnFault(where);
        return false;
    }
}
