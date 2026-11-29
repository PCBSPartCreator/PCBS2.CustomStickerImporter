#include "csi.h"

Il2CppApi il2cpp = {};
GameLayout g_game;

// =====================================================
// Exports
// =====================================================

static bool LoadExports(HMODULE gameAssembly)
{
    struct Export { const char* name; void** target; bool required; };

    const Export exports[] =
    {
        { "il2cpp_domain_get",                  (void**)&il2cpp.domain_get, true },
        { "il2cpp_domain_get_assemblies",       (void**)&il2cpp.domain_get_assemblies, true },
        { "il2cpp_assembly_get_image",          (void**)&il2cpp.assembly_get_image, true },
        { "il2cpp_class_from_name",             (void**)&il2cpp.class_from_name, true },
        { "il2cpp_class_get_method_from_name",  (void**)&il2cpp.class_get_method_from_name, true },
        { "il2cpp_class_get_field_from_name",   (void**)&il2cpp.class_get_field_from_name, true },
        { "il2cpp_field_get_offset",            (void**)&il2cpp.field_get_offset, true },
        { "il2cpp_object_new",                  (void**)&il2cpp.object_new, true },
        { "il2cpp_array_new",                   (void**)&il2cpp.array_new, true },
        { "il2cpp_string_new",                  (void**)&il2cpp.string_new, true },
        { "il2cpp_runtime_invoke",              (void**)&il2cpp.runtime_invoke, true },
        { "il2cpp_runtime_object_init",         (void**)&il2cpp.runtime_object_init, true },
        { "il2cpp_gchandle_new",                (void**)&il2cpp.gchandle_new, true },

        { "il2cpp_string_new_utf16",            (void**)&il2cpp.string_new_utf16, false },
        { "il2cpp_gchandle_free",               (void**)&il2cpp.gchandle_free, false },
        { "il2cpp_gc_wbarrier_set_field",       (void**)&il2cpp.gc_wbarrier_set_field, false },
        { "il2cpp_object_get_class",            (void**)&il2cpp.object_get_class, false },
        { "il2cpp_class_get_nested_types",      (void**)&il2cpp.class_get_nested_types, false },
        { "il2cpp_class_get_name",              (void**)&il2cpp.class_get_name, false },
        { "il2cpp_class_get_methods",           (void**)&il2cpp.class_get_methods, false },
        { "il2cpp_method_get_name",             (void**)&il2cpp.method_get_name, false },
        { "il2cpp_method_get_param_count",      (void**)&il2cpp.method_get_param_count, false },
        { "il2cpp_method_get_param",            (void**)&il2cpp.method_get_param, false },
        { "il2cpp_type_get_name",               (void**)&il2cpp.type_get_name, false },
        { "il2cpp_free",                        (void**)&il2cpp.free_memory, false },
    };

    bool ok = true;

    for (const Export& e : exports)
    {
        *e.target = (void*)GetProcAddress(gameAssembly, e.name);

        if (!*e.target && e.required)
        {
            Logf("[-] Missing IL2CPP export: %s", e.name);
            ok = false;
        }
    }

    if (!il2cpp.object_get_class || !il2cpp.class_get_nested_types || !il2cpp.class_get_name)
        Logf("[!] IL2CPP class APIs missing; LoadedSticker cache disabled.");

    if (!il2cpp.class_get_methods || !il2cpp.method_get_name || !il2cpp.method_get_param_count ||
        !il2cpp.method_get_param || !il2cpp.type_get_name)
        Logf("[!] IL2CPP method APIs missing; exact overload matching disabled.");

    if (!il2cpp.gc_wbarrier_set_field)
        Logf("[!] IL2CPP write barrier missing; injected arrays stay pinned.");

    return ok;
}

// =====================================================
// Types, methods, fields
// =====================================================

Il2CppClass* FindClass(const char* nameSpace, const char* name)
{
    Il2CppDomain* domain = il2cpp.domain_get();
    size_t count = 0;
    const Il2CppAssembly** assemblies = domain ? il2cpp.domain_get_assemblies(domain, &count) : nullptr;

    for (size_t i = 0; assemblies && i < count; ++i)
    {
        const Il2CppImage* image = il2cpp.assembly_get_image(assemblies[i]);
        Il2CppClass* klass = image ? il2cpp.class_from_name(image, nameSpace, name) : nullptr;

        if (klass)
            return klass;
    }

    return nullptr;
}

Il2CppClass* FindNestedClass(Il2CppClass* parent, const char* name)
{
    if (!parent || !il2cpp.class_get_nested_types || !il2cpp.class_get_name)
        return nullptr;

    void* iter = nullptr;

    while (Il2CppClass* nested = il2cpp.class_get_nested_types(parent, &iter))
    {
        const char* nestedName = il2cpp.class_get_name(nested);
        if (nestedName && strcmp(nestedName, name) == 0)
            return nested;
    }

    return nullptr;
}

int FieldOffset(Il2CppClass* klass, const char* name)
{
    Il2CppFieldInfo* field = klass ? il2cpp.class_get_field_from_name(klass, name) : nullptr;
    return field ? (int)il2cpp.field_get_offset(field) : -1;
}

static bool CanInspectMethods()
{
    return il2cpp.class_get_methods && il2cpp.method_get_name &&
        il2cpp.method_get_param_count && il2cpp.method_get_param && il2cpp.type_get_name;
}

static bool TypeNameContains(const Il2CppType* type, const char* wanted)
{
    char* name = type ? il2cpp.type_get_name(type) : nullptr;
    if (!name)
        return false;

    bool contains = strstr(name, wanted) != nullptr;

    if (il2cpp.free_memory)
        il2cpp.free_memory(name);

    return contains;
}

const Il2CppMethodInfo* FindMethodByTypes(Il2CppClass* klass, const char* name,
    const char* const* types, uint32_t count)
{
    if (!klass || !CanInspectMethods())
        return nullptr;

    void* iter = nullptr;

    while (const Il2CppMethodInfo* method = il2cpp.class_get_methods(klass, &iter))
    {
        const char* methodName = il2cpp.method_get_name(method);

        if (!methodName || strcmp(methodName, name) != 0 ||
            il2cpp.method_get_param_count(method) != count)
            continue;

        uint32_t i = 0;
        while (i < count && TypeNameContains(il2cpp.method_get_param(method, i), types[i]))
            ++i;

        if (i == count)
            return method;
    }

    return nullptr;
}

// class_get_method_from_name returns the first match. If a game update adds
// a second overload with the same argument count, the caller should not guess.
bool IsOverloadAmbiguous(Il2CppClass* klass, const char* name, int argc)
{
    if (!il2cpp.class_get_methods || !il2cpp.method_get_name || !il2cpp.method_get_param_count)
        return false;

    void* iter = nullptr;
    int matches = 0;

    while (const Il2CppMethodInfo* method = il2cpp.class_get_methods(klass, &iter))
    {
        const char* methodName = il2cpp.method_get_name(method);

        if (methodName && strcmp(methodName, name) == 0 &&
            (int)il2cpp.method_get_param_count(method) == argc && ++matches > 1)
            return true;
    }

    return false;
}

static const Il2CppMethodInfo* FindMethod(Il2CppClass* klass, const char* name, int argc)
{
    return klass ? il2cpp.class_get_method_from_name(klass, name, argc) : nullptr;
}

// =====================================================
// Managed objects
// =====================================================

bool Invoke(const Il2CppMethodInfo* method, void* obj, void** args, Il2CppObject** result)
{
    Il2CppException* exception = nullptr;
    Il2CppObject* value = il2cpp.runtime_invoke(method, obj, args, &exception);

    if (result)
        *result = exception ? nullptr : value;

    return !exception;
}

void* NewObject(Il2CppClass* klass)
{
    Il2CppObject* obj = klass ? il2cpp.object_new(klass) : nullptr;

    if (obj)
        il2cpp.runtime_object_init(obj);

    return obj;
}

void* NewArray(Il2CppClass* klass, uintptr_t length)
{
    return klass ? il2cpp.array_new(klass, length) : nullptr;
}

void* NewManagedString(const std::wstring& text)
{
    if (il2cpp.string_new_utf16)
        return il2cpp.string_new_utf16(text.c_str(), (int32_t)text.size());

    return il2cpp.string_new(ToUtf8(text).c_str());
}

uintptr_t Pin(void* obj)
{
    return obj ? il2cpp.gchandle_new(obj, false) : 0;
}

void Unpin(uintptr_t& handle)
{
    if (handle && il2cpp.gchandle_free)
        il2cpp.gchandle_free(handle);

    handle = 0;
}

void SetRef(void* obj, int offset, void* value)
{
    if (!obj || offset < 0)
        return;

    void** slot = (void**)((unsigned char*)obj + offset);

    // IL2CPP only uses the slot address, so this also works for struct fields.
    if (il2cpp.gc_wbarrier_set_field)
        il2cpp.gc_wbarrier_set_field((Il2CppObject*)obj, slot, value);
    else
        *slot = value;
}

void SetArrayRef(void* array, uintptr_t index, void* value)
{
    void** data = ArrayData(array);

    if (!data || index >= ArrayLength(array))
        return;

    if (il2cpp.gc_wbarrier_set_field)
        il2cpp.gc_wbarrier_set_field((Il2CppObject*)array, &data[index], value);
    else
        data[index] = value;
}

int ListItems(void* list, void*** outData)
{
    *outData = nullptr;

    if (!list)
        return 0;

    Il2CppClass* klass = il2cpp.object_get_class ? il2cpp.object_get_class((Il2CppObject*)list) : nullptr;
    int itemsOffset = FieldOffset(klass, "_items");
    int sizeOffset = FieldOffset(klass, "_size");

    void* items = GetField<void*>(list, itemsOffset >= 0 ? itemsOffset : 0x10);
    int count = GetField<int>(list, sizeOffset >= 0 ? sizeOffset : 0x18);

    if (!items || count <= 0)
        return 0;

    if ((uintptr_t)count > ArrayLength(items))
        count = (int)ArrayLength(items);

    *outData = ArrayData(items);
    return count;
}

bool ManagedChars(void* str, const wchar_t*& chars, int& length)
{
    if (!str)
        return false;

    length = *(int32_t*)((unsigned char*)str + 0x10);
    chars = (const wchar_t*)((unsigned char*)str + 0x14);
    return length >= 0;
}

bool ManagedStringIs(void* str, const std::wstring& text, bool ignoreCase)
{
    const wchar_t* chars;
    int length;

    return !text.empty() && ManagedChars(str, chars, length) && length == (int)text.size() &&
        CompareStringOrdinal(chars, length, text.c_str(), length, ignoreCase) == CSTR_EQUAL;
}

bool ManagedStringIs(void* str, const wchar_t* prefix, const std::wstring& text)
{
    const wchar_t* chars;
    int length;
    int prefixLength = lstrlenW(prefix);

    return !text.empty() && ManagedChars(str, chars, length) &&
        length == prefixLength + (int)text.size() &&
        CompareStringOrdinal(chars, prefixLength, prefix, prefixLength, FALSE) == CSTR_EQUAL &&
        CompareStringOrdinal(chars + prefixLength, (int)text.size(), text.c_str(), (int)text.size(), FALSE) == CSTR_EQUAL;
}

// =====================================================
// Game layout
// =====================================================

static void ResolveFields()
{
    Il2CppClass* sticker = g_game.caseSticker;
    g_game.sticker.name = FieldOffset(sticker, "name");
    g_game.sticker.index = FieldOffset(sticker, "index");
    g_game.sticker.texture = FieldOffset(sticker, "Texture");
    g_game.sticker.debugHide = FieldOffset(sticker, "debugHide");
    g_game.sticker.isBranded = FieldOffset(sticker, "isBranded");
    g_game.sticker.overrideNumReq = FieldOffset(sticker, "overrideNumReq");
    g_game.sticker.group = FieldOffset(sticker, "group");

    Il2CppClass* group = g_game.caseStickerGroup;
    g_game.group.name = FieldOffset(group, "GroupName");
    g_game.group.image = FieldOffset(group, "GroupImage");
    g_game.group.monochrome = FieldOffset(group, "Monochrome");
    g_game.group.lockLevel = FieldOffset(group, "LockLevel");
    g_game.group.stickers = FieldOffset(group, "Stickers");
    g_game.group.isDlcItem = FieldOffset(group, "isDlcItem");
    g_game.group.dlcPack = FieldOffset(group, "DlcPack");
    g_game.group.prebuildOnly = FieldOffset(group, "PrebuildOnly");
    g_game.group.debugHide = FieldOffset(group, "DebugHide");
    g_game.group.isSeasonal = FieldOffset(group, "IsSeasonal");

    g_game.manager.stickerGroups = FieldOffset(g_game.customCaseManager, "StickerGroups");
    g_game.manager.stickerList = FieldOffset(g_game.customCaseManager, "m_stickerList");

    g_game.loaded.texture = FieldOffset(g_game.loadedSticker, "m_texture");
    g_game.loaded.references = FieldOffset(g_game.loadedSticker, "m_references");
    g_game.loaded.sticker = FieldOffset(g_game.loadedSticker, "m_sticker");

    g_game.ui.currentStickerGroupIndex = FieldOffset(g_game.caseModUI, "CurrentStickerGroupIndex");
    g_game.ui.filteredStickerGroups = FieldOffset(g_game.caseModUI, "FilteredStickerGroups");
    g_game.ui.currentStickerGroupName = FieldOffset(g_game.caseModUI, "CurrentStickerGroupName");

    Il2CppClass* prim = FindClass("", "CasePrimitive");
    g_game.prim.groupName = FieldOffset(prim, "groupName");
    g_game.prim.index = FieldOffset(prim, "index");

    Il2CppClass* screenshot = FindClass("", "ScreenshotMenu");
    g_game.screenshot.allStickers = FieldOffset(screenshot, "m_allStickers");
    g_game.screenshot.currentStickers = FieldOffset(screenshot, "m_currentStickers");
    g_game.screenshot.stickerTextures = FieldOffset(screenshot, "m_stickerTextures");

    if (g_game.manager.stickerGroups < 0)
        Logf("[!] CustomCaseManager.StickerGroups not found; manager injection disabled.");

    if (g_game.manager.stickerList < 0 || g_game.loaded.sticker < 0 || g_game.loaded.texture < 0)
        Logf("[!] LoadedSticker cache layout not found; cache seeding disabled.");

    if (g_game.prim.groupName < 0 || g_game.prim.index < 0)
        Logf("[!] CasePrimitive group/index not found; placed sticker textures may be missing.");
}

static void ResolveIndexedStickerFields()
{
    Il2CppClass* klass = FindNestedClass(g_game.caseModUI, "IndexedSticker");

    // Field offsets of a value type include the header of its boxed form.
    const int header = (int)(sizeof(void*) * 2);
    int caseSticker = FieldOffset(klass, "caseSticker");
    int allowColour = FieldOffset(klass, "allowColour");
    int cachedImage = FieldOffset(klass, "cachedImage");

    if (caseSticker < header || allowColour < header || cachedImage < header)
    {
        Logf("[!] IndexedSticker fields not found by name; using the known layout.");
        return;
    }

    caseSticker -= header;
    allowColour -= header;
    cachedImage -= header;

    if (caseSticker != g_game.indexed.caseSticker || allowColour != g_game.indexed.allowColour ||
        cachedImage != g_game.indexed.cachedImage)
        Logf("[!] IndexedSticker layout changed; using the resolved offsets.");

    g_game.indexed.caseSticker = caseSticker;
    g_game.indexed.allowColour = allowColour;
    g_game.indexed.cachedImage = cachedImage;
}

bool InitIl2Cpp()
{
    HMODULE gameAssembly = GetModuleHandleW(L"GameAssembly.dll");

    if (!gameAssembly)
    {
        Logf("[-] GameAssembly.dll not found.");
        return false;
    }

    if (!LoadExports(gameAssembly))
        return false;

    g_game.texture2D = FindClass("UnityEngine", "Texture2D");
    g_game.color32 = FindClass("UnityEngine", "Color32");
    g_game.sprite = FindClass("UnityEngine", "Sprite");
    g_game.caseSticker = FindClass("", "CaseSticker");
    g_game.caseStickerGroup = FindClass("", "CaseStickerGroup");
    g_game.customCaseManager = FindClass("", "CustomCaseManager");
    g_game.caseModUI = FindClass("", "CaseModUI");
    g_game.loadedSticker = FindNestedClass(g_game.customCaseManager, "LoadedSticker");

    const char* missing =
        !g_game.texture2D ? "UnityEngine.Texture2D" :
        !g_game.color32 ? "UnityEngine.Color32" :
        !g_game.caseSticker ? "CaseSticker" :
        !g_game.caseStickerGroup ? "CaseStickerGroup" :
        !g_game.customCaseManager ? "CustomCaseManager" : nullptr;

    if (missing)
    {
        Logf("[-] Class not found: %s", missing);
        return false;
    }

    // Optional: without these the matching fallback (stock group icon, empty
    // category title, no cache seeding) is used.
    g_game.spriteCreate = FindMethod(g_game.sprite, "Create", 3);
    g_game.setHideFlags = FindMethod(FindClass("UnityEngine", "Object"), "set_hideFlags", 1);
    g_game.tmpSetText = FindMethod(FindClass("TMPro", "TMP_Text"), "set_text", 1);
    g_game.managerGet = FindMethod(g_game.customCaseManager, "Get", 0);

    if (!g_game.spriteCreate)
        Logf("[!] Sprite.Create not found; custom groups use a stock icon.");

    if (!g_game.tmpSetText || !g_game.caseModUI)
        Logf("[!] CaseModUI or TMP_Text.set_text not found; category titles may stay empty.");

    if (!g_game.managerGet)
        Logf("[!] CustomCaseManager.Get not found; the manager is only set up from its own hooks.");

    ResolveFields();
    ResolveIndexedStickerFields();

    if (g_game.sticker.name < 0 || g_game.sticker.index < 0 || g_game.sticker.group < 0 ||
        g_game.group.name < 0 || g_game.group.stickers < 0)
    {
        Logf("[-] Required CaseSticker/CaseStickerGroup fields missing.");
        return false;
    }

    Logf("[+] IL2CPP bridge ready");
    return true;
}
