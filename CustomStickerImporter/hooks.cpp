#include "csi.h"
#include "xpl_api.h"

bool g_active = false;
bool g_hooksInstalled = false;

static XplApi g_xpl = {};

// =====================================================
// Fault guard
// =====================================================

void OnFault(const char* where)
{
    // Detours and the tick only run on the main thread, so a plain flag is enough.
    g_active = false;
    Logf("[-] Fault in %s; custom stickers disabled for this session.", where);
}

int FaultFilter(DWORD code)
{
    return code == EXCEPTION_ACCESS_VIOLATION || code == EXCEPTION_IN_PAGE_ERROR ||
        code == EXCEPTION_DATATYPE_MISALIGNMENT
        ? EXCEPTION_EXECUTE_HANDLER
        : EXCEPTION_CONTINUE_SEARCH;
}

// =====================================================
// Detours
// =====================================================
// Pattern: our part runs inside Guarded, the original always outside of it.
// An original pointer is never null while its detour can run.

static void* (*g_getFilteredStickerGroups)(void*);
static void* (*g_getLocalisedString)(void*, void*);
static bool (*g_hasLoadedSticker)(void*, void*, void**, void*);
static void* (*g_grabTexture)(void*, void*);
static void* (*g_getName)(void*, void*);
static bool (*g_getIsBranded)(void*, void*);
static void (*g_updateStickerScroller)(void*, void*);
static void (*g_setStickerGroup)(void*, void*, void*);
static void* (*g_getTextureByType)(void*, int, int, void*, void*);
static void* (*g_getStickerFromPrim)(void*, int, void*, void*);
static void* (*g_getTextureName)(void*, int, int, void*, void*);
static void* (*g_addStickerToUI)(void*, void*, void*, bool, bool, void*);
static void (*g_addStickerToHierarcy)(void*, void*, void*, int, int, void*, void*, void*);
static void (*g_ssLoadStickers)(void*, void*);
static void (*g_ssLoadBufferedItems)(void*, void*);

static const int STICKER_TYPE = 0;   // CustomCaseManager texture type; BRUSH/THEME stay untouched

// CaseModUI.GetFilteredStickerGroups() -> CaseStickerGroup[]
static void* Hook_GetFilteredStickerGroups(void* method)
{
    if (!g_active)
        return g_getFilteredStickerGroups(method);

    Guarded("GetFilteredStickerGroups", [] { EnsureStickersBuilt(); });

    void* stock = g_getFilteredStickerGroups(method);
    void* result = stock;

    if (g_active)
    {
        Guarded("GetFilteredStickerGroups", [&]
        {
            EnsureManagerSetupFromSingleton();
            PatchCustomGroupFallbacks(stock);

            void* withCustom = nullptr;
            if (AppendMissingCustomGroups(stock, &withCustom))
                result = withCustom;
        });
    }

    return result;
}

// Display text for a custom group or sticker key, or null. rawKey is set when
// the key had no StickerGroupName_/StickerName_ prefix.
static void* ResolveCustomLocalisedString(void* key, bool& rawKey)
{
    rawKey = false;

    for (CustomStickerCategory& c : g_categories)
    {
        if (!c.blocked && ManagedStringIs(key, CSI_GROUP_LOC_PREFIX, c.name))
            return CachedManagedString(c.displayString, c.displayHandle, c.displayName);
    }

    for (CustomSticker& s : g_stickers)
    {
        if (ManagedStringIs(key, CSI_STICKER_LOC_PREFIX, s.id))
            return CachedManagedString(s.nameString, s.nameHandle, s.id);
    }

    // Some UI paths pass the bare group name or sticker id.
    rawKey = true;

    for (CustomStickerCategory& c : g_categories)
    {
        if (!c.blocked && ManagedStringIs(key, c.name, false))
            return CachedManagedString(c.displayString, c.displayHandle, c.displayName);
    }

    for (CustomSticker& s : g_stickers)
    {
        if (ManagedStringIs(key, s.id, false))
            return CachedManagedString(s.nameString, s.nameHandle, s.id);
    }

    return nullptr;
}

// Missing keys come back empty, as a "missing" placeholder or as the key itself.
static bool IsMissingLocalisation(void* text, void* key)
{
    static const wchar_t word[] = L"missing";
    const int wordLength = ARRAYSIZE(word) - 1;
    const wchar_t* chars;
    const wchar_t* keyChars;
    int length;
    int keyLength;

    if (!ManagedChars(text, chars, length) || length == 0)
        return true;

    for (int i = 0; i + wordLength <= length; ++i)
    {
        if (CompareStringOrdinal(chars + i, wordLength, word, wordLength, TRUE) == CSTR_EQUAL)
            return true;
    }

    return ManagedChars(key, keyChars, keyLength) && keyLength == length &&
        memcmp(chars, keyChars, length * sizeof(wchar_t)) == 0;
}

// CaseModUI.GetLocalisedString(string) -> string
static void* Hook_GetLocalisedString(void* key, void* method)
{
    if (!g_active)
        return g_getLocalisedString(key, method);

    void* custom = nullptr;
    bool rawKey = false;
    Guarded("GetLocalisedString", [&] { custom = ResolveCustomLocalisedString(key, rawKey); });

    if (!custom)
        return g_getLocalisedString(key, method);

    if (!rawKey)
        return custom;

    // A bare key can also be a real loc key ("Custom"); a real translation wins.
    void* original = g_getLocalisedString(key, method);
    bool missing = true;
    Guarded("GetLocalisedString", [&] { missing = IsMissingLocalisation(original, key); });

    return missing ? custom : original;
}

// CustomCaseManager.HasLoadedSticker(CaseSticker, out LoadedSticker) -> bool
static bool Hook_HasLoadedSticker(void* self, void* caseSticker, void** outLoaded, void* method)
{
    void* ours = nullptr;

    if (g_active)
    {
        Guarded("HasLoadedSticker", [&]
        {
            EnsureStickersBuilt();
            EnsureManagerSetup(self);

            if (CustomSticker* sticker = FindStickerByManagedSticker(caseSticker))
                ours = sticker->loadedSticker;
        });
    }

    if (!ours)
        return g_hasLoadedSticker(self, caseSticker, outLoaded, method);

    if (outLoaded)
        *outLoaded = ours;

    LOG_ONCE("[*] HasLoadedSticker: served custom LoadedSticker");
    return true;
}

static CustomSticker* StickerOfIndexed(void* indexedSticker)
{
    return FindStickerByManagedSticker(GetField<void*>(indexedSticker, g_game.indexed.caseSticker));
}

// CaseModUI.IndexedSticker.GrabTexture() -> IEnumerator
// Fills cachedImage before the coroutine runs. The original IEnumerator is
// still returned; without it the picker stays in its loading state.
static void* Hook_GrabTexture(void* self, void* method)
{
    if (g_active)
    {
        Guarded("IndexedSticker.GrabTexture", [&]
        {
            CustomSticker* sticker = StickerOfIndexed(self);

            if (sticker && sticker->texture)
            {
                SetField<bool>(self, g_game.indexed.allowColour, false);
                SetRef(self, g_game.indexed.cachedImage, sticker->texture);
            }
        });
    }

    return g_grabTexture(self, method);
}

// CaseModUI.IndexedSticker.name: the original asks the localisation, which
// does not know our ids. Used by the sticker search and the tooltips.
static void* Hook_GetName(void* self, void* method)
{
    void* name = nullptr;

    if (g_active)
    {
        Guarded("IndexedSticker.get_name", [&]
        {
            if (CustomSticker* sticker = StickerOfIndexed(self))
                name = CachedManagedString(sticker->nameString, sticker->nameHandle, sticker->id);
        });
    }

    return name ? name : g_getName(self, method);
}

// CaseModUI.IndexedSticker.isBranded: our PNGs are full colour; otherwise the
// game tints them into a white mask.
static bool Hook_GetIsBranded(void* self, void* method)
{
    bool custom = false;

    if (g_active)
        Guarded("IndexedSticker.get_isBranded", [&] { custom = StickerOfIndexed(self) != nullptr; });

    return custom || g_getIsBranded(self, method);
}

// Runs after the scroller rebuilds, when CurrentStickerGroupIndex is valid.
static void Hook_UpdateStickerScroller(void* self, void* method)
{
    g_updateStickerScroller(self, method);

    if (g_active)
        Guarded("UpdateStickerScroller", [&] { PatchCurrentStickerGroupUi(self); });
}

static void Hook_SetStickerGroup(void* self, void* groupId, void* method)
{
    g_setStickerGroup(self, groupId, method);

    if (g_active)
        Guarded("SetStickerGroup", [&] { PatchCurrentStickerGroupUi(self); });
}

// CustomCaseManager.GetTextureByType(type, index, group) -> Texture
static void* Hook_GetTextureByType(void* self, int type, int index, void* group, void* method)
{
    void* texture = nullptr;

    if (g_active)
    {
        Guarded("GetTextureByType", [&]
        {
            EnsureStickersBuilt();

            CustomSticker* sticker = type == STICKER_TYPE ? FindStickerByGroupAndIndex(group, index) : nullptr;
            texture = sticker ? sticker->texture : nullptr;
        });
    }

    return texture ? texture : g_getTextureByType(self, type, index, group, method);
}

// CustomCaseManager.GetStickerFromPrim(index, group) -> CaseSticker
static void* Hook_GetStickerFromPrim(void* self, int index, void* group, void* method)
{
    void* caseSticker = nullptr;

    if (g_active)
    {
        Guarded("GetStickerFromPrim", [&]
        {
            EnsureStickersBuilt();

            CustomSticker* sticker = FindStickerByGroupAndIndex(group, index);
            caseSticker = sticker ? sticker->managedSticker : nullptr;
        });
    }

    return caseSticker ? caseSticker : g_getStickerFromPrim(self, index, group, method);
}

// CustomCaseManager.GetTextureName(type, index, group) -> string
static void* Hook_GetTextureName(void* self, int type, int index, void* group, void* method)
{
    void* name = nullptr;

    if (g_active)
    {
        Guarded("GetTextureName", [&]
        {
            EnsureStickersBuilt();

            CustomSticker* sticker = type == STICKER_TYPE ? FindStickerByGroupAndIndex(group, index) : nullptr;
            if (sticker)
                name = CachedManagedString(sticker->nameString, sticker->nameHandle, sticker->id);
        });
    }

    return name ? name : g_getTextureName(self, type, index, group, method);
}

// Texture of a placed sticker, from CasePrimitive.groupName/index.
static void* PlacedStickerTexture(void* casePrim)
{
    EnsureStickersBuilt();

    CustomSticker* sticker = FindStickerByGroupAndIndex(
        GetField<void*>(casePrim, g_game.prim.groupName),
        GetField<int>(casePrim, g_game.prim.index, -1));

    if (!sticker || !sticker->texture)
        return nullptr;

    LOG_ONCE("[*] Placed custom sticker resolved");
    return sticker->texture;
}

// CaseCustomisation.AddStickerToUI(prim, texture, isCursor, isFromCreate)
static void* Hook_AddStickerToUI(void* self, void* casePrim, void* texture, bool isCursor, bool isFromCreate, void* method)
{
    if (g_active)
    {
        Guarded("AddStickerToUI", [&]
        {
            if (void* custom = PlacedStickerTexture(casePrim))
                texture = custom;
        });
    }

    return g_addStickerToUI(self, casePrim, texture, isCursor, isFromCreate, method);
}

// CaseCustomisation.AddStickerToHierarcy(hier, prim, listIndex, layer, scale, texture)
// Placement and save restore both end up here; restore skips AddStickerToUI.
// Vector3 scale is larger than 8 bytes, so the ABI passes it by pointer.
static void Hook_AddStickerToHierarcy(void* self, void* hier, void* casePrim, int listIndex,
    int layer, void* scale, void* texture, void* method)
{
    if (g_active)
    {
        Guarded("AddStickerToHierarcy", [&]
        {
            if (void* custom = PlacedStickerTexture(casePrim))
                texture = custom;
        });
    }

    g_addStickerToHierarcy(self, hier, casePrim, listIndex, layer, scale, texture, method);
}

static void Hook_SS_LoadStickers(void* self, void* method)
{
    if (g_active)
    {
        Guarded("ScreenshotMenu.LoadStickers", []
        {
            EnsureStickersBuilt();
            EnsureManagerSetupFromSingleton();
        });
    }

    g_ssLoadStickers(self, method);

    if (g_active)
        Guarded("ScreenshotMenu.LoadStickers", [&] { EnsureScreenshotStickerGroups(self); });
}

static void Hook_SS_LoadBufferedItems(void* self, void* method)
{
    if (g_active)
    {
        Guarded("ScreenshotMenu.LoadBufferedItems", [&]
        {
            EnsureStickersBuilt();
            EnsureManagerSetupFromSingleton();
            EnsureScreenshotStickerGroups(self);
            FillScreenshotStickerTextures(self);
        });
    }

    g_ssLoadBufferedItems(self, method);
}

// =====================================================
// Hook table
// =====================================================

enum HookGroup
{
    HOOK_CORE,          // required; without these custom stickers break
    HOOK_UI_TEXT,       // names, search and category titles
    HOOK_SCREENSHOT,    // screenshot menu
    HOOK_GROUP_COUNT
};

struct HookEntry
{
    const char* cls;
    const char* nested;
    const char* method;
    int argc;
    void* detour;
    void** original;
    HookGroup group;
    void* target;
};

#define HOOK(cls, nested, method, argc, detour, original, group) \
    { cls, nested, method, argc, (void*)detour, (void**)&original, group, nullptr }

static HookEntry g_hooks[] =
{
    HOOK("CaseModUI", nullptr, "GetFilteredStickerGroups", 0, Hook_GetFilteredStickerGroups, g_getFilteredStickerGroups, HOOK_CORE),
    HOOK("CustomCaseManager", nullptr, "HasLoadedSticker", 2, Hook_HasLoadedSticker, g_hasLoadedSticker, HOOK_CORE),
    HOOK("CaseModUI", "IndexedSticker", "GrabTexture", 0, Hook_GrabTexture, g_grabTexture, HOOK_CORE),
    HOOK("CaseModUI", "IndexedSticker", "get_isBranded", 0, Hook_GetIsBranded, g_getIsBranded, HOOK_CORE),
    HOOK("CustomCaseManager", nullptr, "GetTextureByType", 3, Hook_GetTextureByType, g_getTextureByType, HOOK_CORE),
    HOOK("CustomCaseManager", nullptr, "GetStickerFromPrim", 2, Hook_GetStickerFromPrim, g_getStickerFromPrim, HOOK_CORE),
    HOOK("CustomCaseManager", nullptr, "GetTextureName", 3, Hook_GetTextureName, g_getTextureName, HOOK_CORE),
    HOOK("CaseCustomisation", nullptr, "AddStickerToUI", 4, Hook_AddStickerToUI, g_addStickerToUI, HOOK_CORE),
    HOOK("CaseCustomisation", nullptr, "AddStickerToHierarcy", 6, Hook_AddStickerToHierarcy, g_addStickerToHierarcy, HOOK_CORE),

    HOOK("CaseModUI", nullptr, "GetLocalisedString", 1, Hook_GetLocalisedString, g_getLocalisedString, HOOK_UI_TEXT),
    HOOK("CaseModUI", "IndexedSticker", "get_name", 0, Hook_GetName, g_getName, HOOK_UI_TEXT),
    HOOK("CaseModUI", nullptr, "UpdateStickerScroller", 0, Hook_UpdateStickerScroller, g_updateStickerScroller, HOOK_UI_TEXT),
    HOOK("CaseModUI", nullptr, "SetStickerGroup", 1, Hook_SetStickerGroup, g_setStickerGroup, HOOK_UI_TEXT),

    HOOK("ScreenshotMenu", nullptr, "LoadStickers", 0, Hook_SS_LoadStickers, g_ssLoadStickers, HOOK_SCREENSHOT),
    HOOK("ScreenshotMenu", nullptr, "LoadBufferedItems", 0, Hook_SS_LoadBufferedItems, g_ssLoadBufferedItems, HOOK_SCREENSHOT),
};

#undef HOOK

static bool InstallHook(HookEntry& hook)
{
    Il2CppClass* klass = FindClass("", hook.cls);

    if (klass && hook.nested)
        klass = FindNestedClass(klass, hook.nested);

    const Il2CppMethodInfo* method = klass ? il2cpp.class_get_method_from_name(klass, hook.method, hook.argc) : nullptr;

    // The native code pointer is the first field of Il2CppMethodInfo.
    void* target = method ? *(void**)method : nullptr;

    const char* problem =
        !klass ? "class not found" :
        !target ? "method not found" :
        IsOverloadAmbiguous(klass, hook.method, hook.argc) ? "ambiguous overload" :
        !g_xpl.CreateHook(target, hook.detour, hook.original) ? "XPL_CreateHook failed" : nullptr;

    if (problem)
    {
        Logf("[!] Hook skipped (%s): %s%s%s.%s", problem, hook.cls,
            hook.nested ? "." : "", hook.nested ? hook.nested : "", hook.method);
        return false;
    }

    hook.target = target;
    return true;
}

// Only for hooks whose detour cannot be running: the trampoline goes with it.
static void RemoveHook(HookEntry& hook)
{
    if (hook.target && g_xpl.RemoveHook && g_xpl.RemoveHook(hook.target))
    {
        hook.target = nullptr;
        *hook.original = nullptr;
    }
}

// Safe from inside a detour: the trampoline stays valid.
void DisableAllHooks()
{
    for (HookEntry& hook : g_hooks)
    {
        if (hook.target && g_xpl.DisableHook)
            g_xpl.DisableHook(hook.target);
    }
}

// Returns false if a core hook is missing.
bool InstallHooks()
{
    // Finds XPL by its exports; the game also loads the system version.dll.
    if (!XPL_ResolveApi(&g_xpl))
    {
        Logf("[-] PCBS2.XPL hook service not found.");
        return false;
    }

    Logf(g_xpl.RemoveHook
        ? "[+] PCBS2.XPL hook service found"
        : "[!] PCBS2.XPL hook service found (pre-1.0.6, no disable/remove)");

    bool groupOk[HOOK_GROUP_COUNT] = { true, true, true };

    for (HookEntry& hook : g_hooks)
    {
        if (!InstallHook(hook))
            groupOk[hook.group] = false;
    }

    if (!groupOk[HOOK_CORE])
    {
        Logf("[-] Core hook missing; custom stickers disabled.");
        return false;
    }

    // A half-installed optional group is worse than none.
    int installed = 0;

    for (HookEntry& hook : g_hooks)
    {
        if (!groupOk[hook.group])
            RemoveHook(hook);

        installed += hook.target ? 1 : 0;
    }

    if (!groupOk[HOOK_UI_TEXT])
        Logf("[!] UI text hooks incomplete; sticker names and category titles disabled.");

    if (!groupOk[HOOK_SCREENSHOT])
        Logf("[!] Screenshot menu hooks incomplete; custom stickers disabled there.");

    Logf("[+] Hooks: %d/%u installed", installed, (unsigned)ARRAYSIZE(g_hooks));
    return true;
}

// Returns true if XPL can take our hooks back, i.e. unloading us is safe.
bool CanRemoveHooks()
{
    return g_xpl.RemoveHook != nullptr;
}

// Returns true if some hooks may exist.
bool HookServiceFound()
{
    return g_xpl.CreateHook != nullptr;
}
