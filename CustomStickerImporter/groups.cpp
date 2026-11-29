#include "csi.h"

bool g_groupsBuilt = false;

// The game builds a new CustomCaseManager for every save load. The pointer
// alone does not identify it: the GC can place a new one at the old address.
static void* g_setupManager = nullptr;

// =====================================================
// Lookups
// =====================================================

int FindCategoryByGroupName(void* managedName)
{
    if (!managedName)
        return -1;

    for (size_t i = 0; i < g_categories.size(); ++i)
    {
        const CustomStickerCategory& category = g_categories[i];

        if (!category.blocked &&
            (ManagedStringIs(managedName, category.name, false) ||
             ManagedStringIs(managedName, CSI_GROUP_LOC_PREFIX, category.name)))
            return (int)i;
    }

    // Saves made before a folder was renamed in a different case.
    for (size_t i = 0; i < g_categories.size(); ++i)
    {
        if (!g_categories[i].blocked && ManagedStringIs(managedName, g_categories[i].name, true))
            return (int)i;
    }

    return -1;
}

int FindCategoryByGroupObject(void* group)
{
    if (!group)
        return -1;

    for (size_t i = 0; i < g_categories.size(); ++i)
    {
        if (g_categories[i].managedGroup == group)
            return (int)i;
    }

    return FindCategoryByGroupName(GetField<void*>(group, g_game.group.name));
}

CustomSticker* FindStickerByGroupAndIndex(void* groupName, int index)
{
    int category = index >= 0 ? FindCategoryByGroupName(groupName) : -1;
    if (category < 0)
        return nullptr;

    for (CustomSticker& sticker : g_stickers)
    {
        if (sticker.category == category && sticker.gameIndex == index)
            return &sticker;
    }

    return nullptr;
}

CustomSticker* FindStickerByManagedSticker(void* caseSticker)
{
    if (!caseSticker)
        return nullptr;

    for (CustomSticker& sticker : g_stickers)
    {
        if (sticker.managedSticker == caseSticker)
            return &sticker;
    }

    return nullptr;
}

// Strings handed to the game are immutable, so each is created once and pinned.
void* CachedManagedString(void*& cached, uintptr_t& handle, const std::wstring& value)
{
    if (cached)
        return cached;

    void* str = NewManagedString(value);
    uintptr_t pinned = Pin(str);

    if (pinned)
    {
        cached = str;
        handle = pinned;
    }

    return str;
}

// =====================================================
// Building the groups
// =====================================================

// A category named like a stock group would take over that group's lookups
// (same name, same indices), so such categories are skipped.
static void MarkStockNameCollisions(void* manager)
{
    void* groups = GetField<void*>(manager, g_game.manager.stickerGroups);
    void** data = ArrayData(groups);
    uintptr_t count = ArrayLength(groups);
    const int prefixLength = lstrlenW(CSI_GROUP_LOC_PREFIX);

    for (uintptr_t i = 0; data && i < count; ++i)
    {
        const wchar_t* chars;
        int length;

        if (!ManagedChars(GetField<void*>(data[i], g_game.group.name), chars, length))
            continue;

        if (length > prefixLength &&
            CompareStringOrdinal(chars, prefixLength, CSI_GROUP_LOC_PREFIX, prefixLength, FALSE) == CSTR_EQUAL)
        {
            chars += prefixLength;
            length -= prefixLength;
        }

        for (CustomStickerCategory& category : g_categories)
        {
            if (!category.blocked && length == (int)category.name.size() &&
                CompareStringOrdinal(chars, length, category.name.c_str(), length, TRUE) == CSTR_EQUAL)
            {
                category.blocked = true;
                Logf("[!] Category '%s' uses the name of a stock sticker group and was skipped; rename the folder.",
                    ToUtf8(category.name).c_str());
            }
        }
    }
}

static void* CreateCaseSticker(const CustomSticker& source, void* groupName)
{
    void* sticker = NewObject(g_game.caseSticker);
    if (!sticker)
        return nullptr;

    SetRef(sticker, g_game.sticker.name, NewManagedString(source.id));
    SetField<int>(sticker, g_game.sticker.index, source.gameIndex);
    SetRef(sticker, g_game.sticker.group, groupName);
    SetField<bool>(sticker, g_game.sticker.debugHide, false);
    SetField<bool>(sticker, g_game.sticker.isBranded, true);
    SetField<int>(sticker, g_game.sticker.overrideNumReq, 0);
    // Texture stays null here; PatchCustomGroupFallbacks puts a stock reference in
    // so Addressables does not spin on a null key. The real texture comes from the hooks.
    return sticker;
}

static void BuildManagedStickerGroups()
{
    int builtGroups = 0;
    int builtStickers = 0;

    for (size_t c = 0; c < g_categories.size(); ++c)
    {
        CustomStickerCategory& category = g_categories[c];
        category.managedGroup = nullptr;

        if (category.blocked)
            continue;

        std::vector<CustomSticker*> ready;

        for (CustomSticker& sticker : g_stickers)
        {
            if (sticker.texture && sticker.category == (int)c)
                ready.push_back(&sticker);
        }

        void* stickers = ready.empty() ? nullptr : NewArray(g_game.caseSticker, ready.size());
        void* group = stickers ? NewObject(g_game.caseStickerGroup) : nullptr;

        if (!group)
            continue;

        void* groupName = NewManagedString(category.name);

        for (size_t i = 0; i < ready.size(); ++i)
        {
            ready[i]->managedSticker = CreateCaseSticker(*ready[i], groupName);
            SetArrayRef(stickers, i, ready[i]->managedSticker);
        }

        if (!category.sprite)
        {
            void* sprite = CreateSpriteFromTexture(ready[0]->texture, ready[0]->width, ready[0]->height);
            category.spriteHandle = Pin(sprite);
            category.sprite = category.spriteHandle ? sprite : nullptr;
        }

        SetRef(group, g_game.group.name, groupName);
        SetRef(group, g_game.group.image, category.sprite);
        SetRef(group, g_game.group.stickers, stickers);
        SetField<bool>(group, g_game.group.monochrome, false);
        SetField<int>(group, g_game.group.lockLevel, 0);
        SetField<bool>(group, g_game.group.isDlcItem, false);
        SetField<int>(group, g_game.group.dlcPack, 0);
        SetField<bool>(group, g_game.group.prebuildOnly, false);
        SetField<bool>(group, g_game.group.debugHide, false);
        SetField<bool>(group, g_game.group.isSeasonal, false);

        category.groupHandle = Pin(group);
        if (!category.groupHandle)
            continue;

        category.managedGroup = group;
        builtGroups++;
        builtStickers += (int)ready.size();
    }

    g_groupsBuilt = builtGroups > 0;

    if (g_groupsBuilt)
        Logf("[+] Sticker groups: %d (%d stickers)", builtGroups, builtStickers);
    else
        Logf("[!] No sticker group could be built.");
}

static void* GetCurrentManager()
{
    Il2CppObject* manager = nullptr;

    if (g_game.managerGet)
        Invoke(g_game.managerGet, nullptr, nullptr, &manager);

    return manager;
}

// Built lazily on the first sticker request, on the main thread with the GPU
// up; the texture pre-build usually did the uploads already. If nothing could
// be built, retry a few times, then switch the addon off.
void EnsureStickersBuilt()
{
    static bool building = false;
    static int attempts = 0;
    static ULONGLONG lastAttempt = 0;
    const int maxAttempts = 5;

    if (g_groupsBuilt || building || attempts >= maxAttempts)
        return;

    ULONGLONG now = GetTickCount64();
    if (attempts > 0 && now - lastAttempt < 2000)
        return;

    building = true;
    attempts++;
    lastAttempt = now;

    Logf("[*] Building textures (attempt %d)", attempts);
    FinishDecoding();

    if (void* manager = GetCurrentManager())
        MarkStockNameCollisions(manager);

    BuildStickerTextures();
    BuildManagedStickerGroups();
    building = false;

    if (!g_groupsBuilt && attempts >= maxAttempts)
    {
        Logf("[-] No custom sticker could be built; custom stickers disabled for this session.");
        g_active = false;
        DisableAllHooks();
    }
}

// =====================================================
// Group arrays
// =====================================================

// Copy of oldArray plus every built custom group it lacks. Returns false if
// nothing was missing; the caller decides where the new array goes.
bool AppendMissingCustomGroups(void* oldArray, void** outNewArray)
{
    if (!g_groupsBuilt)
        return false;

    uintptr_t oldCount = ArrayLength(oldArray);
    void** oldData = ArrayData(oldArray);
    std::vector<void*> missing;

    for (const CustomStickerCategory& category : g_categories)
    {
        bool present = false;

        for (uintptr_t i = 0; category.managedGroup && !present && i < oldCount; ++i)
            present = oldData[i] == category.managedGroup;

        if (category.managedGroup && !present)
            missing.push_back(category.managedGroup);
    }

    void* newArray = missing.empty() ? nullptr : NewArray(g_game.caseStickerGroup, oldCount + missing.size());
    if (!newArray)
        return false;

    for (uintptr_t i = 0; i < oldCount; ++i)
        SetArrayRef(newArray, i, oldData[i]);

    for (size_t i = 0; i < missing.size(); ++i)
        SetArrayRef(newArray, oldCount + i, missing[i]);

    *outNewArray = newArray;
    return true;
}

static void StoreGroupArray(void* obj, int offset, void* array)
{
    SetRef(obj, offset, array);

    // Without a write barrier the GC could miss the new array; pin it instead.
    if (!il2cpp.gc_wbarrier_set_field)
        Pin(array);
}

// Returns how many groups were added to obj.<field>.
static uintptr_t AppendGroupsToArrayField(void* obj, int offset)
{
    void* oldArray = GetField<void*>(obj, offset);
    void* newArray = nullptr;

    if (!obj || offset < 0 || !AppendMissingCustomGroups(oldArray, &newArray))
        return 0;

    StoreGroupArray(obj, offset, newArray);
    return ArrayLength(newArray) - ArrayLength(oldArray);
}

// Returns how many custom groups were removed from obj.<field>.
static uintptr_t RemoveGroupsFromArrayField(void* obj, int offset)
{
    void* oldArray = GetField<void*>(obj, offset);
    void** oldData = ArrayData(oldArray);
    uintptr_t oldCount = ArrayLength(oldArray);
    std::vector<void*> kept;

    for (uintptr_t i = 0; i < oldCount; ++i)
    {
        if (FindCategoryByGroupObject(oldData[i]) < 0)
            kept.push_back(oldData[i]);
    }

    void* newArray = kept.size() < oldCount ? NewArray(g_game.caseStickerGroup, kept.size()) : nullptr;
    if (!newArray)
        return 0;

    for (size_t i = 0; i < kept.size(); ++i)
        SetArrayRef(newArray, i, kept[i]);

    StoreGroupArray(obj, offset, newArray);
    return oldCount - kept.size();
}

// Our CaseStickers get the first stock texture reference and our groups the
// first stock icon as non-null placeholders. Done once a texture reference was found.
void PatchCustomGroupFallbacks(void* stockGroups)
{
    static bool done = false;

    if (done || !g_groupsBuilt || !stockGroups)
        return;

    void* fallbackSprite = nullptr;
    void* fallbackTexture = nullptr;
    void** groups = ArrayData(stockGroups);
    uintptr_t groupCount = ArrayLength(stockGroups);

    for (uintptr_t g = 0; g < groupCount && !(fallbackSprite && fallbackTexture); ++g)
    {
        if (!groups[g] || FindCategoryByGroupObject(groups[g]) >= 0)
            continue;

        if (!fallbackSprite)
            fallbackSprite = GetField<void*>(groups[g], g_game.group.image);

        void* stickers = GetField<void*>(groups[g], g_game.group.stickers);
        void** stickerData = ArrayData(stickers);

        for (uintptr_t s = 0; !fallbackTexture && s < ArrayLength(stickers); ++s)
            fallbackTexture = GetField<void*>(stickerData[s], g_game.sticker.texture);
    }

    if (!fallbackSprite && !fallbackTexture)
        return;

    int images = 0;
    int textures = 0;

    for (const CustomStickerCategory& category : g_categories)
    {
        if (!category.managedGroup)
            continue;

        if (fallbackSprite && !GetField<void*>(category.managedGroup, g_game.group.image))
        {
            SetRef(category.managedGroup, g_game.group.image, fallbackSprite);
            images++;
        }

        void* stickers = fallbackTexture ? GetField<void*>(category.managedGroup, g_game.group.stickers) : nullptr;
        void** stickerData = ArrayData(stickers);

        for (uintptr_t i = 0; i < ArrayLength(stickers); ++i)
        {
            if (stickerData[i] && !GetField<void*>(stickerData[i], g_game.sticker.texture))
            {
                SetRef(stickerData[i], g_game.sticker.texture, fallbackTexture);
                textures++;
            }
        }
    }

    done = fallbackTexture != nullptr;

    if (images > 0 || textures > 0)
        Logf("[*] Fallback assets patched: %d group icon(s), %d sticker reference(s)", images, textures);
}

// =====================================================
// CustomCaseManager
// =====================================================

static const Il2CppMethodInfo* ListMethod(void* list, const char* name)
{
    Il2CppClass* klass = il2cpp.object_get_class ? il2cpp.object_get_class((Il2CppObject*)list) : nullptr;
    return klass ? il2cpp.class_get_method_from_name(klass, name, 1) : nullptr;
}

// Pre-seeds m_stickerList with a LoadedSticker per custom sticker, so
// HasLoadedSticker finds ours and skips the impossible Addressables load.
static int SeedLoadedStickerCache(void* manager)
{
    void* list = GetField<void*>(manager, g_game.manager.stickerList);
    const Il2CppMethodInfo* add = list ? ListMethod(list, "Add") : nullptr;

    if (!add || !g_game.loadedSticker || g_game.loaded.sticker < 0 || g_game.loaded.texture < 0)
        return 0;

    int seeded = 0;

    for (CustomSticker& sticker : g_stickers)
    {
        void* loaded = sticker.managedSticker ? NewObject(g_game.loadedSticker) : nullptr;
        if (!loaded)
            continue;

        SetRef(loaded, g_game.loaded.sticker, sticker.managedSticker);
        SetRef(loaded, g_game.loaded.texture, sticker.texture);

        // High enough that RemoveReference() never releases our empty handle.
        SetField<int>(loaded, g_game.loaded.references, 1 << 20);

        // One handle per sticker; the previous entry belonged to an older manager.
        Unpin(sticker.loadedHandle);
        sticker.loadedHandle = Pin(loaded);
        sticker.loadedSticker = loaded;

        void* args[1] = { loaded };
        if (Invoke(add, list, args))
            seeded++;
    }

    return seeded;
}

// Removes every cache entry pointing at one of our stickers: the ones we
// seeded and any the game created itself while the addon was inactive.
static int RemoveCustomLoadedStickers(void* manager)
{
    void* list = GetField<void*>(manager, g_game.manager.stickerList);
    void** data = nullptr;
    int count = ListItems(list, &data);
    std::vector<void*> ours;

    for (int i = 0; i < count; ++i)
    {
        if (FindStickerByManagedSticker(GetField<void*>(data[i], g_game.loaded.sticker)))
            ours.push_back(data[i]);
    }

    const Il2CppMethodInfo* remove = ours.empty() ? nullptr : ListMethod(list, "Remove");
    int removed = 0;

    for (void* loaded : ours)
    {
        void* args[1] = { loaded };
        Il2CppObject* result = nullptr;

        // List.Remove returns a boxed bool.
        if (remove && Invoke(remove, list, args, &result) && result &&
            *(bool*)((unsigned char*)result + 2 * sizeof(void*)))
            removed++;
    }

    return removed;
}

static bool ManagerHasCustomGroups(void* manager)
{
    if (g_game.manager.stickerGroups < 0)
        return true;

    void* groups = GetField<void*>(manager, g_game.manager.stickerGroups);
    void** data = ArrayData(groups);

    for (uintptr_t i = 0; i < ArrayLength(groups); ++i)
    {
        for (const CustomStickerCategory& category : g_categories)
        {
            if (category.managedGroup && data[i] == category.managedGroup)
                return true;
        }
    }

    return false;
}

void EnsureManagerSetup(void* manager)
{
    if (!manager || !g_groupsBuilt)
        return;

    if (manager == g_setupManager && ManagerHasCustomGroups(manager))
        return;

    g_setupManager = manager;

    // Entries left from an earlier activation would shadow the fresh ones.
    int stale = RemoveCustomLoadedStickers(manager);
    if (stale > 0)
        Logf("[*] Removed %d stale LoadedSticker entries", stale);

    int seeded = SeedLoadedStickerCache(manager);

    // Placement and save restore resolve group/index pairs through StickerGroups.
    uintptr_t injected = AppendGroupsToArrayField(manager, g_game.manager.stickerGroups);

    Logf("[*] Sticker manager set up: %u group(s), %d cache entries", (unsigned)injected, seeded);
}

void EnsureManagerSetupFromSingleton()
{
    EnsureManagerSetup(GetCurrentManager());
}

// =====================================================
// Picker UI
// =====================================================

// The game leaves the header empty for our groups.
void PatchCurrentStickerGroupUi(void* caseModUi)
{
    if (!caseModUi || !g_groupsBuilt || !g_game.tmpSetText)
        return;

    int current = GetField<int>(caseModUi, g_game.ui.currentStickerGroupIndex, -1);
    void* groups = GetField<void*>(caseModUi, g_game.ui.filteredStickerGroups);

    if (current < 0 || (uintptr_t)current >= ArrayLength(groups))
        return;

    int category = FindCategoryByGroupObject(ArrayData(groups)[current]);
    void* title = GetField<void*>(caseModUi, g_game.ui.currentStickerGroupName);

    if (category < 0 || !title)
        return;

    CustomStickerCategory& c = g_categories[category];
    void* args[1] = { CachedManagedString(c.displayString, c.displayHandle, c.displayName) };

    if (Invoke(g_game.tmpSetText, title, args))
        LOG_ONCE("[*] Patched custom sticker category title");
}

// =====================================================
// Screenshot menu (keeps its own group list and texture cache)
// =====================================================

void EnsureScreenshotStickerGroups(void* screenshotMenu)
{
    if (!screenshotMenu || !g_groupsBuilt)
        return;

    PatchCustomGroupFallbacks(GetField<void*>(screenshotMenu, g_game.screenshot.allStickers));

    if (AppendGroupsToArrayField(screenshotMenu, g_game.screenshot.allStickers) > 0)
        LOG_ONCE("[*] ScreenshotMenu: appended custom sticker groups");
}

void FillScreenshotStickerTextures(void* screenshotMenu)
{
    if (!screenshotMenu || !g_groupsBuilt)
        return;

    void** stickers = nullptr;
    int count = ListItems(GetField<void*>(screenshotMenu, g_game.screenshot.currentStickers), &stickers);
    void* textures = GetField<void*>(screenshotMenu, g_game.screenshot.stickerTextures);
    int patched = 0;

    for (int i = 0; i < count && (uintptr_t)i < ArrayLength(textures); ++i)
    {
        CustomSticker* sticker = FindStickerByManagedSticker(stickers[i]);

        // CaseStickers the game copied from ours: match by group name and index.
        if (!sticker && stickers[i])
            sticker = FindStickerByGroupAndIndex(GetField<void*>(stickers[i], g_game.sticker.group),
                GetField<int>(stickers[i], g_game.sticker.index, -1));

        if (sticker && sticker->texture)
        {
            SetArrayRef(textures, i, sticker->texture);
            patched++;
        }
    }

    if (patched > 0)
        LOG_ONCE("[*] ScreenshotMenu: filled custom sticker textures");
}

// =====================================================
// Activation
// =====================================================
// Entry points for switching the addon off and on at runtime, e.g. from the
// XPL main menu. Textures and groups stay built, so Activate is cheap; the
// next sticker request injects the groups again.

void Deactivate()
{
    if (!g_active)
        return;

    g_active = false;

    void* manager = GetCurrentManager();
    uintptr_t groups = manager ? RemoveGroupsFromArrayField(manager, g_game.manager.stickerGroups) : 0;
    int cached = manager ? RemoveCustomLoadedStickers(manager) : 0;
    g_setupManager = nullptr;

    Logf("[*] Deactivated: removed %u group(s), %d cache entries", (unsigned)groups, cached);
}

void Activate()
{
    if (g_active || !g_hooksInstalled)
        return;

    g_setupManager = nullptr;
    g_active = true;
    Logf("[*] Activated");
}
