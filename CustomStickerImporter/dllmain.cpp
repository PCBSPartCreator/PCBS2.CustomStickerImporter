// Custom Sticker Importer for PC Building Simulator 2
//
// Loads custom PNG stickers from:
//   addons/CustomStickerImporter/
//
// Root-level PNGs become the "Custom" category. Subfolders become their own
// categories. This repository intentionally does not ship game files, metadata
// dumps or proprietary assets.

#include "pch.h"
#include <wincodec.h>
#include <objbase.h>
#include <string>
#include <vector>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <algorithm>

#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "ole32.lib")

// =====================================================
// Constants / data model
// =====================================================

static std::string g_gameDir;
static std::string g_addonDir;
static HANDLE g_logFile = INVALID_HANDLE_VALUE;

struct CustomSticker
{
    std::string id;          // Display name, normally the file name without .png.
    std::string stableId;    // Stable save/load key.
    std::string categoryKey;
    std::vector<unsigned char> bytes;

    void* texture = nullptr;
    uint32_t textureHandle = 0;
    bool textureReady = false;

    int width = 0;
    int height = 0;

    void* sprite = nullptr;
    uint32_t spriteHandle = 0;
    bool spriteReady = false;

    void* managedSticker = nullptr;

    // Persisted sticker index. The group name is stored separately by the game.
    int gameIndex = -1;

    void* loadedSticker = nullptr;
    uint32_t loadedHandle = 0;
};

struct CustomStickerCategory
{
    std::string name;
    std::string key;
    void* managedGroup = nullptr;
    uint32_t groupHandle = 0;
};

static std::vector<CustomSticker> g_stickers;
static std::vector<CustomStickerCategory> g_categories;

static void Log(const std::string& text);
static void LogOnce(bool& flag, const std::string& text);

// Logs a message only the first time this exact call site is reached.
#define LOG_ONCE(text) do { static bool logged_ = false; LogOnce(logged_, (text)); } while (0)
static void* GetArrayData(void* array);
static std::string NormalizeKey(std::string value);

// =====================================================
// IL2CPP / Unity bridge
// =====================================================

struct Il2CppDomain;
struct Il2CppAssembly;
struct Il2CppImage;
struct Il2CppClass;
struct Il2CppMethodInfo;
struct Il2CppObject;
struct Il2CppException;
struct Il2CppFieldInfo;
struct Il2CppString;
struct Il2CppType;

typedef Il2CppDomain* (*t_il2cpp_domain_get)();
typedef const Il2CppAssembly** (*t_il2cpp_domain_get_assemblies)(Il2CppDomain*, size_t*);
typedef const Il2CppImage* (*t_il2cpp_assembly_get_image)(const Il2CppAssembly*);
typedef Il2CppClass* (*t_il2cpp_class_from_name)(const Il2CppImage*, const char*, const char*);
typedef const Il2CppMethodInfo* (*t_il2cpp_class_get_method_from_name)(Il2CppClass*, const char*, int);
typedef Il2CppObject* (*t_il2cpp_object_new)(Il2CppClass*);
typedef void* (*t_il2cpp_array_new)(Il2CppClass*, uintptr_t);
typedef Il2CppObject* (*t_il2cpp_runtime_invoke)(const Il2CppMethodInfo*, void*, void**, Il2CppException**);
typedef uint32_t(*t_il2cpp_gchandle_new)(void*, bool);
typedef void* (*t_il2cpp_thread_current)();
typedef void* (*t_il2cpp_thread_attach)(Il2CppDomain*);
typedef void  (*t_il2cpp_thread_detach)(void*);
typedef Il2CppFieldInfo* (*t_il2cpp_class_get_field_from_name)(Il2CppClass*, const char*);
typedef size_t(*t_il2cpp_field_get_offset)(Il2CppFieldInfo*);
typedef Il2CppString* (*t_il2cpp_string_new)(const char*);
typedef void (*t_il2cpp_runtime_object_init)(Il2CppObject*);
typedef Il2CppClass* (*t_il2cpp_object_get_class)(Il2CppObject*);
typedef Il2CppClass* (*t_il2cpp_class_get_nested_types)(Il2CppClass*, void**);
typedef const char* (*t_il2cpp_class_get_name)(Il2CppClass*);
typedef const Il2CppMethodInfo* (*t_il2cpp_class_get_methods)(Il2CppClass*, void**);
typedef const char* (*t_il2cpp_method_get_name)(const Il2CppMethodInfo*);
typedef uint32_t(*t_il2cpp_method_get_param_count)(const Il2CppMethodInfo*);
typedef const Il2CppType* (*t_il2cpp_method_get_param)(const Il2CppMethodInfo*, uint32_t);
typedef char* (*t_il2cpp_type_get_name)(const Il2CppType*);
typedef void (*t_il2cpp_free)(void*);

static t_il2cpp_domain_get g_il2cpp_domain_get = nullptr;
static t_il2cpp_domain_get_assemblies g_il2cpp_domain_get_assemblies = nullptr;
static t_il2cpp_assembly_get_image g_il2cpp_assembly_get_image = nullptr;
static t_il2cpp_class_from_name g_il2cpp_class_from_name = nullptr;
static t_il2cpp_class_get_method_from_name g_il2cpp_class_get_method_from_name = nullptr;
static t_il2cpp_object_new g_il2cpp_object_new = nullptr;
static t_il2cpp_array_new g_il2cpp_array_new = nullptr;
static t_il2cpp_runtime_invoke g_il2cpp_runtime_invoke = nullptr;
static t_il2cpp_gchandle_new g_il2cpp_gchandle_new = nullptr;
static t_il2cpp_thread_current g_il2cpp_thread_current = nullptr;
static t_il2cpp_thread_attach g_il2cpp_thread_attach = nullptr;
static t_il2cpp_thread_detach g_il2cpp_thread_detach = nullptr;
static t_il2cpp_class_get_field_from_name g_il2cpp_class_get_field_from_name = nullptr;
static t_il2cpp_field_get_offset g_il2cpp_field_get_offset = nullptr;
static t_il2cpp_string_new g_il2cpp_string_new = nullptr;
static t_il2cpp_runtime_object_init g_il2cpp_runtime_object_init = nullptr;
static t_il2cpp_object_get_class g_il2cpp_object_get_class = nullptr;
static t_il2cpp_class_get_nested_types g_il2cpp_class_get_nested_types = nullptr;
static t_il2cpp_class_get_name g_il2cpp_class_get_name = nullptr;
static t_il2cpp_class_get_methods g_il2cpp_class_get_methods = nullptr;
static t_il2cpp_method_get_name g_il2cpp_method_get_name = nullptr;
static t_il2cpp_method_get_param_count g_il2cpp_method_get_param_count = nullptr;
static t_il2cpp_method_get_param g_il2cpp_method_get_param = nullptr;
static t_il2cpp_type_get_name g_il2cpp_type_get_name = nullptr;
static t_il2cpp_free g_il2cpp_free = nullptr;

static Il2CppClass* g_color32Class = nullptr;
static Il2CppClass* g_texture2DClass = nullptr;
static Il2CppClass* g_spriteClass = nullptr;
static const Il2CppMethodInfo* g_spriteCreateMethod = nullptr;

static Il2CppClass* g_caseStickerClass = nullptr;
static Il2CppClass* g_caseStickerGroupClass = nullptr;
static Il2CppClass* g_customCaseManagerClass = nullptr;
static Il2CppClass* g_caseModUIClass = nullptr;
static Il2CppClass* g_tmpTextClass = nullptr;
static const Il2CppMethodInfo* g_tmpSetTextMethod = nullptr;
static const Il2CppMethodInfo* g_customCaseManagerGetMethod = nullptr;
static Il2CppClass* g_casePrimitiveClass = nullptr;
static Il2CppClass* g_unityObjectClass = nullptr;

// CustomCaseManager.LoadedSticker (nested) — resolved lazily for the texture cache.
static Il2CppClass* g_loadedStickerClass = nullptr;

static bool g_categoriesBuilt = false;

// CaseModUI.GetFilteredStickerGroups hook.
typedef void* (*t_GetFilteredStickerGroups)(void* methodInfo);
static t_GetFilteredStickerGroups g_getFilteredStickerGroups_orig = nullptr;

// CaseModUI.GetLocalisedString(string)
typedef void* (*t_GetLocalisedString)(void* input, void* methodInfo);
static t_GetLocalisedString g_getLocalisedString_orig = nullptr;

// CustomCaseManager.HasLoadedSticker(CaseSticker, out LoadedSticker)
typedef bool (*t_HasLoadedSticker)(void* self, void* sticker, void** outLoaded, void* methodInfo);
static t_HasLoadedSticker g_hasLoadedSticker_orig = nullptr;

// Runtime / save / placement hooks.
typedef void* (*t_GetTextureByType)(void* self, int type, int index, void* customTheme, void* methodInfo);
typedef void* (*t_GetStickerFromPrim)(void* self, int index, void* customTheme, void* methodInfo);
typedef void* (*t_GetTextureName)(void* self, int type, int index, void* group, void* methodInfo);

static t_GetTextureByType g_getTextureByType_orig = nullptr;
static t_GetStickerFromPrim g_getStickerFromPrim_orig = nullptr;
static t_GetTextureName g_getTextureName_orig = nullptr;

// CaseModUI.IndexedSticker.GrabTexture()
typedef void* (*t_IndexedStickerGrabTexture)(void* self, void* methodInfo);
static t_IndexedStickerGrabTexture g_indexedStickerGrabTexture_orig = nullptr;

// CaseModUI.IndexedSticker.name getter. The original goes through localisation;
// custom sticker ids do not exist in the localisation database.
typedef void* (*t_IndexedStickerGetName)(void* self, void* methodInfo);
static t_IndexedStickerGetName g_indexedStickerGetName_orig = nullptr;

// Custom PNGs must read as full-colour, else the game tints them to a white mask.
typedef bool (*t_IndexedStickerGetBool)(void* self, void* methodInfo);
static t_IndexedStickerGetBool g_indexedStickerGetIsBranded_orig = nullptr;

// Category title is written when the scroller refreshes / the game switches
// to our group (the game leaves the header empty for our injected group).
typedef void (*t_UpdateStickerScroller)(void* self, void* methodInfo);
typedef void (*t_SetStickerGroup)(void* self, void* groupId, void* methodInfo);
static t_UpdateStickerScroller g_updateStickerScroller_orig = nullptr;
static t_SetStickerGroup g_setStickerGroup_orig = nullptr;

typedef bool (*XPL_CreateHookFn)(void* target, void* detour, void** original);
static XPL_CreateHookFn g_xplCreateHook = nullptr;

static const char* CSI_ROOT_CATEGORY_NAME = "Custom";
static const char* CSI_GROUP_LOC_PREFIX = "StickerGroupName_";

struct Il2CppArrayHeader
{
    void* klass;
    void* monitor;
    void* bounds;
    uintptr_t max_length;
};

struct UnityRect
{
    float x;
    float y;
    float width;
    float height;
};

struct UnityVector2
{
    float x;
    float y;
};

static int FieldOffset(Il2CppClass* klass, const char* name)
{
    if (!klass || !g_il2cpp_class_get_field_from_name || !g_il2cpp_field_get_offset)
        return -1;

    Il2CppFieldInfo* field = g_il2cpp_class_get_field_from_name(klass, name);
    return field ? (int)g_il2cpp_field_get_offset(field) : -1;
}

template <typename T>
static void SetField(void* obj, int offset, T value)
{
    if (obj && offset >= 0)
        *(T*)((unsigned char*)obj + offset) = value;
}

template <typename T>
static T GetField(void* obj, int offset, T fallback = T{})
{
    return (obj && offset >= 0)
        ? *(T*)((unsigned char*)obj + offset)
        : fallback;
}

struct CaseStickerFields
{
    int name = -1;
    int index = -1;
    int texture = -1;
    int debugHide = -1;
    int isBranded = -1;
    int overrideNumReq = -1;
    int group = -1;

    bool required() const { return name >= 0 && index >= 0 && group >= 0; }
};

struct CaseStickerGroupFields
{
    int name = -1;
    int image = -1;
    int monochrome = -1;
    int lockLevel = -1;
    int stickers = -1;
    int isDlcItem = -1;
    int dlcPack = -1;
    int prebuildOnly = -1;
    int debugHide = -1;
    int isSeasonal = -1;

    bool required() const { return name >= 0 && stickers >= 0; }
};

struct CustomCaseManagerFields
{
    int stickerGroups = -1;
    int stickerList = -1;
};

struct CaseModUIFields
{
    int currentStickerGroupIndex = -1;
    int filteredStickerGroups = -1;
    int currentStickerGroupName = -1;

    bool available() const
    {
        return currentStickerGroupIndex >= 0 &&
            filteredStickerGroups >= 0 &&
            currentStickerGroupName >= 0;
    }
};

struct CasePrimitiveFields
{
    int groupName = -1;
    int index = -1;

    bool available() const { return groupName >= 0 && index >= 0; }
};

struct LoadedStickerFields
{
    int texture = -1;
    int references = -1;
    int sticker = -1;

    bool required() const { return texture >= 0 && sticker >= 0; }
};

struct ScreenshotMenuFields
{
    bool resolved = false;
    int allStickers = -1;
    int currentStickers = -1;
    int stickerTextures = -1;

    bool groupsAvailable() const { return allStickers >= 0; }
    bool texturesAvailable() const { return currentStickers >= 0 && stickerTextures >= 0; }
};

static CaseStickerFields g_caseStickerFields;
static CaseStickerGroupFields g_caseStickerGroupFields;
static CustomCaseManagerFields g_customCaseManagerFields;
static CaseModUIFields g_caseModUiFields;
static CasePrimitiveFields g_casePrimitiveFields;
static LoadedStickerFields g_loadedStickerFields;
static ScreenshotMenuFields g_screenshotMenuFields;
static Il2CppClass* g_screenshotMenuClass = nullptr;

static uintptr_t ArrayLength(void* array)
{
    if (!array)
        return 0;

    return ((Il2CppArrayHeader*)array)->max_length;
}

static void** ArrayDataRef(void* array)
{
    return (void**)GetArrayData(array);
}

static void* NewManagedString(const std::string& value)
{
    if (!g_il2cpp_string_new)
        return nullptr;

    return g_il2cpp_string_new(value.c_str());
}

static void InitManagedObject(void* obj)
{
    if (obj && g_il2cpp_runtime_object_init)
        g_il2cpp_runtime_object_init((Il2CppObject*)obj);
}

static void* GetArrayData(void* array)
{
    if (!array)
        return nullptr;

    return (void*)((unsigned char*)array + sizeof(Il2CppArrayHeader));
}

struct GcThreadGuard
{
    void* attached;

    GcThreadGuard()
        : attached(nullptr)
    {
        if (!g_il2cpp_thread_current ||
            !g_il2cpp_thread_attach ||
            !g_il2cpp_domain_get)
        {
            return;
        }

        if (!g_il2cpp_thread_current())
        {
            Il2CppDomain* domain = g_il2cpp_domain_get();

            if (domain)
                attached = g_il2cpp_thread_attach(domain);
        }
    }

    ~GcThreadGuard()
    {
        if (attached && g_il2cpp_thread_detach)
            g_il2cpp_thread_detach(attached);
    }
};

static Il2CppClass* FindClass(const char* nameSpace, const char* name)
{
    if (!g_il2cpp_domain_get ||
        !g_il2cpp_domain_get_assemblies ||
        !g_il2cpp_assembly_get_image ||
        !g_il2cpp_class_from_name)
    {
        return nullptr;
    }

    Il2CppDomain* domain = g_il2cpp_domain_get();
    if (!domain)
        return nullptr;

    size_t count = 0;
    const Il2CppAssembly** assemblies =
        g_il2cpp_domain_get_assemblies(domain, &count);

    if (!assemblies)
        return nullptr;

    for (size_t i = 0; i < count; ++i)
    {
        const Il2CppImage* image = g_il2cpp_assembly_get_image(assemblies[i]);
        if (!image)
            continue;

        Il2CppClass* klass =
            g_il2cpp_class_from_name(image, nameSpace, name);

        if (klass)
            return klass;
    }

    return nullptr;
}

static Il2CppClass* ResolveNestedClass(Il2CppClass* parent, const char* nestedName)
{
    if (!parent || !nestedName ||
        !g_il2cpp_class_get_nested_types ||
        !g_il2cpp_class_get_name)
    {
        return nullptr;
    }

    void* iter = nullptr;
    Il2CppClass* nested = nullptr;

    while ((nested = g_il2cpp_class_get_nested_types(parent, &iter)) != nullptr)
    {
        const char* name = g_il2cpp_class_get_name(nested);
        if (name && strcmp(name, nestedName) == 0)
            return nested;
    }

    return nullptr;
}

static bool ResolveCoreFieldOffsets()
{
    g_caseStickerFields.name = FieldOffset(g_caseStickerClass, "name");
    g_caseStickerFields.index = FieldOffset(g_caseStickerClass, "index");
    g_caseStickerFields.texture = FieldOffset(g_caseStickerClass, "Texture");
    g_caseStickerFields.debugHide = FieldOffset(g_caseStickerClass, "debugHide");
    g_caseStickerFields.isBranded = FieldOffset(g_caseStickerClass, "isBranded");
    g_caseStickerFields.overrideNumReq = FieldOffset(g_caseStickerClass, "overrideNumReq");
    g_caseStickerFields.group = FieldOffset(g_caseStickerClass, "group");

    g_caseStickerGroupFields.name = FieldOffset(g_caseStickerGroupClass, "GroupName");
    g_caseStickerGroupFields.image = FieldOffset(g_caseStickerGroupClass, "GroupImage");
    g_caseStickerGroupFields.monochrome = FieldOffset(g_caseStickerGroupClass, "Monochrome");
    g_caseStickerGroupFields.lockLevel = FieldOffset(g_caseStickerGroupClass, "LockLevel");
    g_caseStickerGroupFields.stickers = FieldOffset(g_caseStickerGroupClass, "Stickers");
    g_caseStickerGroupFields.isDlcItem = FieldOffset(g_caseStickerGroupClass, "isDlcItem");
    g_caseStickerGroupFields.dlcPack = FieldOffset(g_caseStickerGroupClass, "DlcPack");
    g_caseStickerGroupFields.prebuildOnly = FieldOffset(g_caseStickerGroupClass, "PrebuildOnly");
    g_caseStickerGroupFields.debugHide = FieldOffset(g_caseStickerGroupClass, "DebugHide");
    g_caseStickerGroupFields.isSeasonal = FieldOffset(g_caseStickerGroupClass, "IsSeasonal");

    g_customCaseManagerFields.stickerGroups = FieldOffset(g_customCaseManagerClass, "StickerGroups");
    g_customCaseManagerFields.stickerList = FieldOffset(g_customCaseManagerClass, "m_stickerList");

    if (g_caseModUIClass)
    {
        g_caseModUiFields.currentStickerGroupIndex = FieldOffset(g_caseModUIClass, "CurrentStickerGroupIndex");
        g_caseModUiFields.filteredStickerGroups = FieldOffset(g_caseModUIClass, "FilteredStickerGroups");
        g_caseModUiFields.currentStickerGroupName = FieldOffset(g_caseModUIClass, "CurrentStickerGroupName");
    }

    if (g_casePrimitiveClass)
    {
        g_casePrimitiveFields.groupName = FieldOffset(g_casePrimitiveClass, "groupName");
        g_casePrimitiveFields.index = FieldOffset(g_casePrimitiveClass, "index");
    }

    if (!g_caseStickerFields.required() || !g_caseStickerGroupFields.required())
    {
        Log("Required CaseSticker/CaseStickerGroup field offsets missing.");
        return false;
    }

    if (g_customCaseManagerFields.stickerGroups < 0)
        Log("CustomCaseManager.StickerGroups offset not found; manager injection may be disabled.");

    if (g_customCaseManagerFields.stickerList < 0)
        Log("CustomCaseManager.m_stickerList offset not found; cache seeding may be disabled.");

    if (!g_casePrimitiveFields.available())
        Log("CasePrimitive group/index offsets not found; placed sticker texture hook may be disabled.");

    return true;
}

static bool ResolveLoadedStickerFields(Il2CppClass* loadedStickerClass)
{
    if (!loadedStickerClass)
        return false;

    g_loadedStickerFields.texture = FieldOffset(loadedStickerClass, "m_texture");
    g_loadedStickerFields.references = FieldOffset(loadedStickerClass, "m_references");
    g_loadedStickerFields.sticker = FieldOffset(loadedStickerClass, "m_sticker");
    return g_loadedStickerFields.required();
}

static bool ResolveScreenshotMenuFields()
{
    if (g_screenshotMenuFields.resolved)
        return g_screenshotMenuFields.groupsAvailable() || g_screenshotMenuFields.texturesAvailable();

    g_screenshotMenuFields.resolved = true;
    g_screenshotMenuClass = FindClass("", "ScreenshotMenu");

    if (!g_screenshotMenuClass)
        return false;

    g_screenshotMenuFields.allStickers = FieldOffset(g_screenshotMenuClass, "m_allStickers");
    g_screenshotMenuFields.currentStickers = FieldOffset(g_screenshotMenuClass, "m_currentStickers");
    g_screenshotMenuFields.stickerTextures = FieldOffset(g_screenshotMenuClass, "m_stickerTextures");
    return g_screenshotMenuFields.groupsAvailable() || g_screenshotMenuFields.texturesAvailable();
}

static bool TypeNameContains(const Il2CppType* type, const char* wanted)
{
    if (!type || !wanted || !wanted[0] || !g_il2cpp_type_get_name)
        return false;

    char* rawName = g_il2cpp_type_get_name(type);

    if (!rawName)
        return false;

    bool contains = strstr(rawName, wanted) != nullptr;

    if (g_il2cpp_free)
        g_il2cpp_free(rawName);

    return contains;
}

static const Il2CppMethodInfo* FindMethodByParamTypes(
    Il2CppClass* klass,
    const char* methodName,
    const std::vector<std::string>& wantedTypes)
{
    if (!klass || !methodName ||
        !g_il2cpp_class_get_methods ||
        !g_il2cpp_method_get_name ||
        !g_il2cpp_method_get_param_count ||
        !g_il2cpp_method_get_param ||
        !g_il2cpp_type_get_name)
    {
        return nullptr;
    }

    void* iter = nullptr;
    const Il2CppMethodInfo* method = nullptr;

    while ((method = g_il2cpp_class_get_methods(klass, &iter)) != nullptr)
    {
        const char* currentName = g_il2cpp_method_get_name(method);

        if (!currentName || strcmp(currentName, methodName) != 0)
            continue;

        uint32_t paramCount = g_il2cpp_method_get_param_count(method);

        if (paramCount != (uint32_t)wantedTypes.size())
            continue;

        bool matches = true;

        for (uint32_t i = 0; i < paramCount; ++i)
        {
            const Il2CppType* paramType = g_il2cpp_method_get_param(method, i);

            if (!TypeNameContains(paramType, wantedTypes[i].c_str()))
            {
                matches = false;
                break;
            }
        }

        if (matches)
            return method;
    }

    return nullptr;
}

static bool InitIl2Cpp()
{
    HMODULE gameAssembly = GetModuleHandleA("GameAssembly.dll");

    if (!gameAssembly)
    {
        Log("GameAssembly.dll not found.");
        return false;
    }

#define LOAD_IL2CPP(name) \
    g_##name = (t_##name)GetProcAddress(gameAssembly, #name); \
    if (!g_##name) { Log("Missing IL2CPP export: " #name); return false; }

    LOAD_IL2CPP(il2cpp_domain_get)
    LOAD_IL2CPP(il2cpp_domain_get_assemblies)
    LOAD_IL2CPP(il2cpp_assembly_get_image)
    LOAD_IL2CPP(il2cpp_class_from_name)
    LOAD_IL2CPP(il2cpp_class_get_method_from_name)
    LOAD_IL2CPP(il2cpp_object_new)
    LOAD_IL2CPP(il2cpp_array_new)
    LOAD_IL2CPP(il2cpp_runtime_invoke)
    LOAD_IL2CPP(il2cpp_gchandle_new)
    LOAD_IL2CPP(il2cpp_thread_attach)
    LOAD_IL2CPP(il2cpp_class_get_field_from_name)
    LOAD_IL2CPP(il2cpp_field_get_offset)
    LOAD_IL2CPP(il2cpp_string_new)
    LOAD_IL2CPP(il2cpp_runtime_object_init)

#undef LOAD_IL2CPP

    g_il2cpp_thread_current =
        (t_il2cpp_thread_current)GetProcAddress(gameAssembly, "il2cpp_thread_current");

    g_il2cpp_thread_detach =
        (t_il2cpp_thread_detach)GetProcAddress(gameAssembly, "il2cpp_thread_detach");

    if (!g_il2cpp_thread_current || !g_il2cpp_thread_detach)
        Log("Optional IL2CPP thread APIs missing; GC guard may be degraded.");

    // Remaining optional class/method-introspection exports. None of these are
    // required for the mod to function; missing ones just disable specific
    // fallback paths (logged individually below).
    struct OptionalExport { const char* name; void** target; };
    OptionalExport optionalExports[] = {
        { "il2cpp_object_get_class",       (void**)&g_il2cpp_object_get_class },
        { "il2cpp_class_get_nested_types", (void**)&g_il2cpp_class_get_nested_types },
        { "il2cpp_class_get_name",         (void**)&g_il2cpp_class_get_name },
        { "il2cpp_class_get_methods",      (void**)&g_il2cpp_class_get_methods },
        { "il2cpp_method_get_name",        (void**)&g_il2cpp_method_get_name },
        { "il2cpp_method_get_param_count", (void**)&g_il2cpp_method_get_param_count },
        { "il2cpp_method_get_param",       (void**)&g_il2cpp_method_get_param },
        { "il2cpp_type_get_name",          (void**)&g_il2cpp_type_get_name },
        { "il2cpp_free",                   (void**)&g_il2cpp_free },
    };

    for (const OptionalExport& exp : optionalExports)
        *exp.target = (void*)GetProcAddress(gameAssembly, exp.name);

    if (!g_il2cpp_object_get_class ||
        !g_il2cpp_class_get_nested_types ||
        !g_il2cpp_class_get_name)
    {
        Log("Optional IL2CPP class APIs missing; LoadedSticker cache disabled.");
    }

    if (!g_il2cpp_class_get_methods ||
        !g_il2cpp_method_get_name ||
        !g_il2cpp_method_get_param_count ||
        !g_il2cpp_method_get_param ||
        !g_il2cpp_type_get_name)
    {
        Log("Optional IL2CPP method/type APIs missing; exact Unity overload matching disabled.");
    }

    GcThreadGuard guard;

    g_color32Class = FindClass("UnityEngine", "Color32");
    g_texture2DClass = FindClass("UnityEngine", "Texture2D");
    g_spriteClass = FindClass("UnityEngine", "Sprite");
    g_casePrimitiveClass = FindClass("", "CasePrimitive");
    g_unityObjectClass = FindClass("UnityEngine", "Object");

    g_caseStickerClass = FindClass("", "CaseSticker");
    g_caseStickerGroupClass = FindClass("", "CaseStickerGroup");
    g_customCaseManagerClass = FindClass("", "CustomCaseManager");
    g_caseModUIClass = FindClass("", "CaseModUI");
    g_tmpTextClass = FindClass("TMPro", "TMP_Text");

    if (g_tmpTextClass)
    {
        g_tmpSetTextMethod =
            g_il2cpp_class_get_method_from_name(g_tmpTextClass, "set_text", 1);

        if (!g_tmpSetTextMethod)
            Log("TMP_Text.set_text(string) not found; category title fallback disabled.");
    }
    else
    {
        Log("TMPro.TMP_Text class not found; category title fallback disabled.");
    }

    if (!g_caseModUIClass)
        Log("CaseModUI class not found; category/current sticker UI fallback disabled.");

    if (!g_customCaseManagerClass)
    {
        Log("CustomCaseManager class not found.");
        return false;
    }

    g_customCaseManagerGetMethod =
        g_il2cpp_class_get_method_from_name(g_customCaseManagerClass, "Get", 0);

    if (!g_customCaseManagerGetMethod)
        Log("CustomCaseManager.Get() not found; texture cache may not seed.");

    if (!g_caseStickerClass)
    {
        Log("CaseSticker class not found.");
        return false;
    }

    if (!g_caseStickerGroupClass)
    {
        Log("CaseStickerGroup class not found.");
        return false;
    }

    if (!g_color32Class)
        Log("UnityEngine.Color32 class not found; SetPixels32 texture upload disabled.");

    if (!g_texture2DClass)
    {
        Log("UnityEngine.Texture2D class not found.");
        return false;
    }

    // Optional. If this fails, the mod uses a base game's GroupImage fallback.
    if (g_spriteClass)
    {
        g_spriteCreateMethod =
            g_il2cpp_class_get_method_from_name(g_spriteClass, "Create", 3);

        if (!g_spriteCreateMethod)
            Log("Sprite.Create(Texture2D, Rect, Vector2) not found; using fallback group image.");
    }
    else
    {
        Log("UnityEngine.Sprite class not found; using fallback group image.");
    }

    if (!ResolveCoreFieldOffsets())
        return false;

    Log("IL2CPP / Unity bridge ready.");
    return true;
}

// =====================================================
// PNG decode / Texture2D / Sprite building
// =====================================================

static bool ReadPngSize(const std::vector<unsigned char>& bytes, int& width, int& height)
{
    if (bytes.size() < 24)
        return false;

    const unsigned char pngSig[8] = {
        0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'
    };

    if (memcmp(&bytes[0], pngSig, 8) != 0)
        return false;

    width =
        ((int)bytes[16] << 24) |
        ((int)bytes[17] << 16) |
        ((int)bytes[18] << 8) |
        ((int)bytes[19]);

    height =
        ((int)bytes[20] << 24) |
        ((int)bytes[21] << 16) |
        ((int)bytes[22] << 8) |
        ((int)bytes[23]);

    return width > 0 && height > 0;
}

template <typename T>
static void SafeRelease(T*& value)
{
    if (value)
    {
        value->Release();
        value = nullptr;
    }
}

// Tries the exact-signature lookup first (distinguishes overloads by param
// type), then falls back to a plain name+argc lookup if that fails. Used for
// the single-signature Unity method lookups below; the Texture2D constructor
// has two genuinely different signatures and keeps its own explicit fallback
// chain further down so the preference order there stays exactly as before.
static const Il2CppMethodInfo* ResolveMethod(Il2CppClass* klass, const char* name,
    const std::vector<std::string>& wantedTypes, int fallbackArgc)
{
    const Il2CppMethodInfo* method = FindMethodByParamTypes(klass, name, wantedTypes);

    if (!method)
        method = g_il2cpp_class_get_method_from_name(klass, name, fallbackArgc);

    return method;
}

static bool DecodePngToRgba32WithWic(
    const std::vector<unsigned char>& bytes,
    std::vector<unsigned char>& rgba,
    int& width,
    int& height)
{
    rgba.clear();
    width = 0;
    height = 0;

    if (bytes.empty() || bytes.size() > 0x7fffffff)
        return false;

    HRESULT coHr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    bool coUninit = SUCCEEDED(coHr);

    // The game/Unity may already have initialized COM as STA. That is fine for
    // WIC; we can still create/use WIC objects on this thread.
    if (FAILED(coHr) && coHr != RPC_E_CHANGED_MODE)
        return false;

    IWICImagingFactory* factory = nullptr;
    IWICStream* stream = nullptr;
    IWICBitmapDecoder* decoder = nullptr;
    IWICBitmapFrameDecode* frame = nullptr;
    IWICFormatConverter* converter = nullptr;

    HRESULT hr = CoCreateInstance(
        CLSID_WICImagingFactory,
        nullptr,
        CLSCTX_INPROC_SERVER,
        IID_PPV_ARGS(&factory)
    );

    if (SUCCEEDED(hr))
        hr = factory->CreateStream(&stream);

    if (SUCCEEDED(hr))
    {
        hr = stream->InitializeFromMemory(
            (BYTE*)bytes.data(),
            (DWORD)bytes.size()
        );
    }

    if (SUCCEEDED(hr))
    {
        hr = factory->CreateDecoderFromStream(
            stream,
            nullptr,
            WICDecodeMetadataCacheOnLoad,
            &decoder
        );
    }

    if (SUCCEEDED(hr))
        hr = decoder->GetFrame(0, &frame);

    UINT w = 0;
    UINT h = 0;

    if (SUCCEEDED(hr))
        hr = frame->GetSize(&w, &h);

    if (SUCCEEDED(hr) && (w == 0 || h == 0 || w > 8192 || h > 8192))
        hr = E_FAIL;

    if (SUCCEEDED(hr))
        hr = factory->CreateFormatConverter(&converter);

    if (SUCCEEDED(hr))
    {
        // Force any PNG variant to 32-bit RGBA; this build leaves indexed/tRNS PNGs white.
        hr = converter->Initialize(
            frame,
            GUID_WICPixelFormat32bppRGBA,
            WICBitmapDitherTypeNone,
            nullptr,
            0.0,
            WICBitmapPaletteTypeCustom
        );
    }

    if (SUCCEEDED(hr))
    {
        const UINT stride = w * 4;
        const UINT imageSize = stride * h;
        std::vector<unsigned char> topDown(imageSize);

        hr = converter->CopyPixels(
            nullptr,
            stride,
            imageSize,
            topDown.data()
        );

        if (SUCCEEDED(hr))
        {
            // Keep WIC's top-row-first order so previews aren't flipped vertically.
            rgba.swap(topDown);

            width = (int)w;
            height = (int)h;
        }
    }

    SafeRelease(converter);
    SafeRelease(frame);
    SafeRelease(decoder);
    SafeRelease(stream);
    SafeRelease(factory);

    if (coUninit)
        CoUninitialize();

    return SUCCEEDED(hr) && !rgba.empty() && width > 0 && height > 0;
}
static void* CreateManagedColor32ArrayFromTopDownRgba(
    const std::vector<unsigned char>& rgba,
    int width,
    int height)
{
    if (!g_color32Class ||
        !g_il2cpp_array_new ||
        rgba.empty() ||
        width <= 0 ||
        height <= 0)
    {
        return nullptr;
    }

    const size_t pixelCount = (size_t)width * (size_t)height;
    const size_t expectedSize = pixelCount * 4u;

    if (rgba.size() != expectedSize)
        return nullptr;

    void* array = g_il2cpp_array_new(g_color32Class, (uintptr_t)pixelCount);

    if (!array)
        return nullptr;

    unsigned char* dst = (unsigned char*)GetArrayData(array);

    if (!dst)
        return nullptr;

    // SetPixels32 wants bottom-row-first; WIC gives top-row-first, so flip while copying.
    for (int y = 0; y < height; ++y)
    {
        const unsigned char* srcRow =
            rgba.data() + ((size_t)(height - 1 - y) * (size_t)width * 4u);

        unsigned char* dstRow =
            dst + ((size_t)y * (size_t)width * 4u);

        memcpy(dstRow, srcRow, (size_t)width * 4u);
    }

    return array;
}

// Keep script-created assets out of UnloadUnusedAssets, which runs on save load
// and would otherwise free the GPU texture (leaving a white shell on reload).
static void MarkDontUnload(void* unityObj)
{
    if (!unityObj || !g_unityObjectClass || !g_il2cpp_runtime_invoke)
        return;
    static const Il2CppMethodInfo* setHideFlags = nullptr;
    if (!setHideFlags)
        setHideFlags = g_il2cpp_class_get_method_from_name(g_unityObjectClass, "set_hideFlags", 1);
    if (!setHideFlags)
        return;
    int flags = 61; // HideFlags.HideAndDontSave (includes DontUnloadUnusedAsset)
    void* args[1] = { &flags };
    Il2CppException* ex = nullptr;
    g_il2cpp_runtime_invoke(setHideFlags, unityObj, args, &ex);
}

static void* CreateTexture2DWithColor32Pixels(
    const std::vector<unsigned char>& rgba,
    int width,
    int height,
    const std::string& stickerId)
{
    GcThreadGuard guard;

    if (!g_texture2DClass ||
        !g_color32Class ||
        !g_il2cpp_object_new ||
        !g_il2cpp_class_get_method_from_name ||
        !g_il2cpp_runtime_invoke ||
        rgba.empty() ||
        width <= 0 ||
        height <= 0)
    {
        return nullptr;
    }

    // Method lookups are stable per process, so resolve them only once instead
    // of rescanning the method table for every sticker.
    static bool methodsResolved = false;
    static const Il2CppMethodInfo* textureCtor = nullptr;
    static bool ctorHasLinearArg = true;
    static const Il2CppMethodInfo* setPixels32 = nullptr;
    static const Il2CppMethodInfo* apply2 = nullptr;
    static const Il2CppMethodInfo* apply0 = nullptr;

    if (!methodsResolved)
    {
        methodsResolved = true;

        // Prefer the (int, int, TextureFormat, bool mipChain, bool linear)
        // constructor, then fall back through the shorter/legacy overloads in
        // the same order as before.
        textureCtor = FindMethodByParamTypes(g_texture2DClass, ".ctor",
            { "System.Int32", "System.Int32", "UnityEngine.TextureFormat",
              "System.Boolean", "System.Boolean" });

        if (!textureCtor)
        {
            textureCtor = FindMethodByParamTypes(g_texture2DClass, ".ctor",
                { "System.Int32", "System.Int32", "UnityEngine.TextureFormat",
                  "System.Boolean" });
            ctorHasLinearArg = false;
        }

        if (!textureCtor)
        {
            textureCtor = g_il2cpp_class_get_method_from_name(g_texture2DClass, ".ctor", 5);
            ctorHasLinearArg = true;
        }

        if (!textureCtor)
        {
            textureCtor = g_il2cpp_class_get_method_from_name(g_texture2DClass, ".ctor", 4);
            ctorHasLinearArg = false;
        }

        setPixels32 = ResolveMethod(g_texture2DClass, "SetPixels32",
            { "UnityEngine.Color32" }, 1);

        apply2 = ResolveMethod(g_texture2DClass, "Apply",
            { "System.Boolean", "System.Boolean" }, 2);

        apply0 = g_il2cpp_class_get_method_from_name(g_texture2DClass, "Apply", 0);
    }

    if (!textureCtor || !setPixels32 || (!apply2 && !apply0))
    {
        Log("Texture2D SetPixels32 path unavailable for: " + stickerId);
        return nullptr;
    }

    Il2CppObject* texture = g_il2cpp_object_new(g_texture2DClass);

    if (!texture)
    {
        Log("Failed to allocate SetPixels32 Texture2D object for: " + stickerId);
        return nullptr;
    }

    int textureFormatRgba32 = 4; // UnityEngine.TextureFormat.RGBA32
    bool mipChain = false;
    bool linear = false;

    void* ctorArgs5[5];
    ctorArgs5[0] = &width;
    ctorArgs5[1] = &height;
    ctorArgs5[2] = &textureFormatRgba32;
    ctorArgs5[3] = &mipChain;
    ctorArgs5[4] = &linear;

    void* ctorArgs4[4];
    ctorArgs4[0] = &width;
    ctorArgs4[1] = &height;
    ctorArgs4[2] = &textureFormatRgba32;
    ctorArgs4[3] = &mipChain;

    Il2CppException* ctorException = nullptr;
    g_il2cpp_runtime_invoke(
        textureCtor,
        texture,
        ctorHasLinearArg ? ctorArgs5 : ctorArgs4,
        &ctorException
    );

    if (ctorException)
    {
        Log("Texture2D SetPixels32 constructor threw for: " + stickerId);
        return nullptr;
    }

    void* colorArray = CreateManagedColor32ArrayFromTopDownRgba(rgba, width, height);

    if (!colorArray)
    {
        Log("Failed to create managed Color32[] pixel array for: " + stickerId);
        return nullptr;
    }

    void* setArgs[1] = { colorArray };
    Il2CppException* setException = nullptr;
    g_il2cpp_runtime_invoke(setPixels32, texture, setArgs, &setException);

    if (setException)
    {
        Log("Texture2D.SetPixels32(Color32[]) threw for: " + stickerId);
        return nullptr;
    }

    Il2CppException* applyException = nullptr;

    if (apply2)
    {
        bool updateMipmaps = false;
        bool makeNoLongerReadable = false;
        void* applyArgs[2];
        applyArgs[0] = &updateMipmaps;
        applyArgs[1] = &makeNoLongerReadable;
        g_il2cpp_runtime_invoke(apply2, texture, applyArgs, &applyException);
    }
    else
    {
        g_il2cpp_runtime_invoke(apply0, texture, nullptr, &applyException);
    }

    if (applyException)
    {
        Log("Texture2D.SetPixels32 Apply threw for: " + stickerId);
        return nullptr;
    }

    MarkDontUnload(texture);
    return texture;
}
// PNG -> Texture2D: WIC-decode to RGBA32, then SetPixels32. LoadImage is broken on this
// build and a raw upload goes white, so neither of those paths is used.
static void* CreateTexture2DFromPngBytes(
    const std::vector<unsigned char>& bytes,
    const std::string& stickerId,
    int& width,
    int& height)
{
    GcThreadGuard guard;

    if (!g_texture2DClass || !g_il2cpp_object_new ||
        !g_il2cpp_runtime_invoke || bytes.empty())
    {
        Log("Texture2D bridge unavailable for: " + stickerId);
        return nullptr;
    }

    std::vector<unsigned char> rgba;
    int w = 0, h = 0;
    if (!DecodePngToRgba32WithWic(bytes, rgba, w, h) || w <= 0 || h <= 0)
    {
        Log("WIC decode failed for: " + stickerId);
        return nullptr;
    }

    void* texture = CreateTexture2DWithColor32Pixels(rgba, w, h, stickerId);
    if (!texture)
        return nullptr;

    width = w;
    height = h;
    return texture;
}

static void* CreateSpriteFromTexture(void* texture, int width, int height)
{
    if (!texture || !g_spriteCreateMethod || width <= 0 || height <= 0)
        return nullptr;

    GcThreadGuard guard;

    UnityRect rect;
    rect.x = 0.0f;
    rect.y = 0.0f;
    rect.width = (float)width;
    rect.height = (float)height;

    UnityVector2 pivot;
    pivot.x = 0.5f;
    pivot.y = 0.5f;

    void* args[3];
    args[0] = texture;
    args[1] = &rect;
    args[2] = &pivot;

    Il2CppException* exc = nullptr;

    Il2CppObject* sprite =
        g_il2cpp_runtime_invoke(
            g_spriteCreateMethod,
            nullptr,
            args,
            &exc
        );

    if (exc) { Log("Sprite.Create THREW exception"); return nullptr; }
    if (!sprite) { Log("Sprite.Create returned NULL");   return nullptr; }

    MarkDontUnload(sprite);
    return sprite;
}

static void BuildStickerTextures()
{
    GcThreadGuard guard;

    int ready = 0;
    int failed = 0;

    for (CustomSticker& sticker : g_stickers)
    {
        if (sticker.textureReady && sticker.texture)
        {
            ready++;
            continue;
        }

        void* texture = CreateTexture2DFromPngBytes(sticker.bytes, sticker.id, sticker.width, sticker.height);

        if (!texture)
        {
            Log("Failed to create Texture2D for sticker: " + sticker.id);
            failed++;
            continue;
        }

        sticker.texture = texture;
        sticker.textureHandle = g_il2cpp_gchandle_new(texture, false);
        sticker.textureReady = sticker.textureHandle != 0;

        if (sticker.textureReady)
        {
            // The raw PNG bytes are only needed to build the texture; release
            // them so large sticker packs do not sit in memory twice.
            std::vector<unsigned char>().swap(sticker.bytes);

            void* sprite = CreateSpriteFromTexture(
                sticker.texture,
                sticker.width,
                sticker.height
            );

            if (sprite)
            {
                sticker.sprite = sprite;
                sticker.spriteHandle = g_il2cpp_gchandle_new(sprite, false);
                sticker.spriteReady = sticker.spriteHandle != 0;

                if (!sticker.spriteReady)
                    Log("Sprite created but GCHandle failed for sticker: " + sticker.id);
            }

            ready++;
        }
        else
        {
            Log("Texture2D created but GCHandle failed for sticker: " + sticker.id);
            failed++;
        }
    }

    Log("Texture build complete: " +
        std::to_string(ready) + " ready, " +
        std::to_string(failed) + " failed");
}

static bool CategoryKnown(const std::string& name)
{
    std::string key = NormalizeKey(name);

    for (const CustomStickerCategory& category : g_categories)
    {
        if (category.key == key)
            return true;
    }

    return false;
}

static bool HasAnyManagedCategory()
{
    for (const CustomStickerCategory& category : g_categories)
    {
        if (category.managedGroup)
            return true;
    }

    return false;
}

// Builds a CaseStickerGroup[] that contains everything from oldArr plus any
// managed custom-sticker groups that are missing from it. Returns false and
// leaves *outNewArr untouched if there was nothing to add (or nothing to add
// to, e.g. classes/categories not ready). The caller decides what to do with
// the array (assign it, GC-handle it, log about it) since that differs slightly
// between the manager, the picker hook and the screenshot menu.
static bool AppendMissingCustomGroups(void* oldArr, void** outNewArr)
{
    if (!HasAnyManagedCategory() || !g_caseStickerGroupClass || !g_il2cpp_array_new)
        return false;

    uintptr_t oldCount = oldArr ? ArrayLength(oldArr) : 0;
    void** oldData = oldArr ? ArrayDataRef(oldArr) : nullptr;

    std::vector<void*> missingGroups;

    for (const CustomStickerCategory& category : g_categories)
    {
        void* group = category.managedGroup;
        if (!group)
            continue;

        bool alreadyPresent = false;
        for (uintptr_t i = 0; i < oldCount; ++i)
        {
            if (oldData && oldData[i] == group)
            {
                alreadyPresent = true;
                break;
            }
        }

        if (!alreadyPresent)
            missingGroups.push_back(group);
    }

    if (missingGroups.empty())
        return false;

    void* newArr = g_il2cpp_array_new(
        g_caseStickerGroupClass,
        oldCount + (uintptr_t)missingGroups.size()
    );

    if (!newArr)
        return false;

    void** newData = ArrayDataRef(newArr);

    for (uintptr_t i = 0; i < oldCount; ++i)
        newData[i] = oldData ? oldData[i] : nullptr;

    for (size_t i = 0; i < missingGroups.size(); ++i)
        newData[oldCount + (uintptr_t)i] = missingGroups[i];

    *outNewArr = newArr;
    return true;
}

static void BuildManagedStickerGroups()
{
    GcThreadGuard guard;

    if (!g_caseStickerClass || !g_caseStickerGroupClass)
    {
        Log("Cannot build CaseStickerGroups: classes missing.");
        return;
    }

    if (!g_caseStickerFields.required() || !g_caseStickerGroupFields.required())
    {
        Log("Cannot build CaseStickerGroups: required field offsets missing.");
        return;
    }

    const CaseStickerFields& stickerFields = g_caseStickerFields;
    const CaseStickerGroupFields& groupFields = g_caseStickerGroupFields;

    int builtGroups = 0;
    int builtStickers = 0;

    for (CustomStickerCategory& category : g_categories)
    {
        category.managedGroup = nullptr;
        category.groupHandle = 0;

        std::vector<CustomSticker*> readyStickers;

        for (CustomSticker& sticker : g_stickers)
        {
            if (sticker.textureReady && sticker.categoryKey == category.key)
                readyStickers.push_back(&sticker);
        }

        if (readyStickers.empty())
            continue;

        void* stickerArray = g_il2cpp_array_new(
            g_caseStickerClass,
            (uintptr_t)readyStickers.size()
        );

        if (!stickerArray)
        {
            Log("Failed to create CaseSticker array for category: " + category.name);
            continue;
        }

        void** stickerArrayData = ArrayDataRef(stickerArray);

        for (size_t i = 0; i < readyStickers.size(); ++i)
        {
            CustomSticker* source = readyStickers[i];
            void* stickerObj = g_il2cpp_object_new(g_caseStickerClass);

            if (!stickerObj)
            {
                Log("Failed to allocate CaseSticker object: " + source->stableId);
                continue;
            }

            InitManagedObject(stickerObj);

            SetField<void*>(stickerObj, stickerFields.name, NewManagedString(source->id));
            SetField<int>(stickerObj, stickerFields.index, source->gameIndex);

            // Real texture is supplied by the hooks. A stock reference is patched later
            // so Addressables does not spin forever on a null key.
            SetField<void*>(stickerObj, stickerFields.texture, nullptr);

            SetField<bool>(stickerObj, stickerFields.debugHide, false);
            SetField<bool>(stickerObj, stickerFields.isBranded, true);
            SetField<int>(stickerObj, stickerFields.overrideNumReq, 0);
            SetField<void*>(stickerObj, stickerFields.group, NewManagedString(category.name));

            source->managedSticker = stickerObj;
            stickerArrayData[i] = stickerObj;
        }

        void* groupObj = g_il2cpp_object_new(g_caseStickerGroupClass);

        if (!groupObj)
        {
            Log("Failed to allocate CaseStickerGroup object for category: " + category.name);
            continue;
        }

        InitManagedObject(groupObj);

        void* groupSprite = nullptr;

        for (const CustomSticker* ready : readyStickers)
        {
            if (ready->spriteReady && ready->sprite)
            {
                groupSprite = ready->sprite;
                break;
            }
        }

        SetField<void*>(groupObj, groupFields.name, NewManagedString(category.name));
        SetField<void*>(groupObj, groupFields.image, groupSprite);
        SetField<bool>(groupObj, groupFields.monochrome, false);
        SetField<int>(groupObj, groupFields.lockLevel, 0);
        SetField<void*>(groupObj, groupFields.stickers, stickerArray);
        SetField<bool>(groupObj, groupFields.isDlcItem, false);
        SetField<int>(groupObj, groupFields.dlcPack, 0);
        SetField<bool>(groupObj, groupFields.prebuildOnly, false);
        SetField<bool>(groupObj, groupFields.debugHide, false);
        SetField<bool>(groupObj, groupFields.isSeasonal, false);

        category.managedGroup = groupObj;
        category.groupHandle = g_il2cpp_gchandle_new(groupObj, false);

        if (!category.groupHandle)
        {
            Log("CaseStickerGroup created but GCHandle failed for category: " + category.name);
            category.managedGroup = nullptr;
            continue;
        }

        Log("Managed CaseStickerGroup ready: " + category.name +
            " with " + std::to_string(readyStickers.size()) + " sticker(s)." +
            (groupSprite ? "" : " Group image fallback pending."));

        builtGroups++;
        builtStickers += (int)readyStickers.size();
    }

    g_categoriesBuilt = builtGroups > 0;

    if (!g_categoriesBuilt)
    {
        Log("No ready stickers for managed CaseStickerGroups.");
        return;
    }

    Log("Managed custom sticker categories ready: " +
        std::to_string(builtGroups) + " group(s), " +
        std::to_string(builtStickers) + " sticker(s).");
}

// =====================================================
// Managed sticker groups / CustomCaseManager injection
// =====================================================
// Pre-seed the game's own cache (m_stickerList) with a LoadedSticker per custom sticker so
// HasLoadedSticker finds ours and skips the impossible addressable load. LoadedSticker layout
// from dump: base m_handle/m_texture/m_references, then m_sticker.

static Il2CppClass* ResolveLoadedStickerClass()
{
    if (g_loadedStickerClass)
        return g_loadedStickerClass;

    g_loadedStickerClass =
        ResolveNestedClass(g_customCaseManagerClass, "LoadedSticker");

    return g_loadedStickerClass;
}

static void SeedLoadedStickerCache(void* managerObj)
{
    if (!managerObj)
        return;

    GcThreadGuard guard;

    Il2CppClass* lsClass = ResolveLoadedStickerClass();

    if (!lsClass)
    {
        Log("LoadedSticker class not found; cannot seed texture cache.");
        return;
    }

    if (g_customCaseManagerFields.stickerList < 0)
    {
        Log("CustomCaseManager.m_stickerList offset not found.");
        return;
    }

    void* stickerList = GetField<void*>(managerObj, g_customCaseManagerFields.stickerList);

    if (!stickerList)
    {
        Log("CustomCaseManager.m_stickerList is null on manager.");
        return;
    }

    Il2CppClass* listClass =
        g_il2cpp_object_get_class
        ? g_il2cpp_object_get_class((Il2CppObject*)stickerList)
        : nullptr;

    const Il2CppMethodInfo* addMethod =
        listClass
        ? g_il2cpp_class_get_method_from_name(listClass, "Add", 1)
        : nullptr;

    if (!addMethod)
    {
        Log("List<LoadedSticker>.Add not found.");
        return;
    }

    if (!ResolveLoadedStickerFields(lsClass))
    {
        Log("LoadedSticker field offsets missing.");
        return;
    }

    int seeded = 0;

    for (CustomSticker& s : g_stickers)
    {
        if (!s.textureReady || !s.managedSticker || !s.texture)
            continue;

        void* loaded = g_il2cpp_object_new(lsClass);

        if (!loaded)
        {
            Log("Failed to allocate LoadedSticker for: " + s.id);
            continue;
        }

        InitManagedObject(loaded);

        SetField<void*>(loaded, g_loadedStickerFields.sticker, s.managedSticker);
        SetField<void*>(loaded, g_loadedStickerFields.texture, s.texture);

        // Pin references high so RemoveReference() never frees our empty handle.
        if (g_loadedStickerFields.references >= 0)
            SetField<int>(loaded, g_loadedStickerFields.references, 1 << 20);

        s.loadedSticker = loaded;
        s.loadedHandle = g_il2cpp_gchandle_new(loaded, false);

        Il2CppException* exc = nullptr;
        void* args[1] = { loaded };
        g_il2cpp_runtime_invoke(addMethod, stickerList, args, &exc);

        if (exc)
        {
            Log("List<LoadedSticker>.Add threw for sticker: " + s.id);
            continue;
        }

        seeded++;
    }

    Log("Seeded LoadedSticker cache: " +
        std::to_string(seeded) + " entry(ies).");
}

static void AppendUtf8(std::string& out, uint32_t cp)
{
    if (cp <= 0x7F)
    {
        out.push_back((char)cp);
    }
    else if (cp <= 0x7FF)
    {
        out.push_back((char)(0xC0 | (cp >> 6)));
        out.push_back((char)(0x80 | (cp & 0x3F)));
    }
    else if (cp <= 0xFFFF)
    {
        out.push_back((char)(0xE0 | (cp >> 12)));
        out.push_back((char)(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back((char)(0x80 | (cp & 0x3F)));
    }
    else
    {
        out.push_back((char)(0xF0 | (cp >> 18)));
        out.push_back((char)(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back((char)(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back((char)(0x80 | (cp & 0x3F)));
    }
}

static std::string ManagedStringToUtf8(void* managed)
{
    if (!managed)
        return std::string();

    int32_t len = *(int32_t*)((unsigned char*)managed + 0x10);
    const uint16_t* chars = (const uint16_t*)((unsigned char*)managed + 0x14);

    if (len <= 0 || len > 4096)
        return std::string();

    std::string out;
    out.reserve((size_t)len);

    for (int i = 0; i < len; ++i)
    {
        uint32_t cp = chars[i];

        // Decode surrogate pairs so filenames with non-ASCII characters still
        // round-trip through localisation/getter hooks.
        if (cp >= 0xD800 && cp <= 0xDBFF && i + 1 < len)
        {
            uint32_t lo = chars[i + 1];
            if (lo >= 0xDC00 && lo <= 0xDFFF)
            {
                cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                ++i;
            }
        }

        AppendUtf8(out, cp);
    }

    return out;
}

static CustomStickerCategory* FindCategoryByGroupKey(const std::string& key)
{
    if (key.empty())
        return nullptr;

    for (CustomStickerCategory& category : g_categories)
    {
        if (key == category.name ||
            key == std::string(CSI_GROUP_LOC_PREFIX) + category.name)
            return &category;
    }

    std::string normalized = NormalizeKey(key);
    for (CustomStickerCategory& category : g_categories)
    {
        if (normalized == category.key)
            return &category;
    }

    return nullptr;
}

static CustomStickerCategory* FindCategoryByManagedString(void* managed)
{
    if (!managed)
        return nullptr;

    return FindCategoryByGroupKey(ManagedStringToUtf8(managed));
}

static bool IsCustomGroupString(void* managed)
{
    return FindCategoryByManagedString(managed) != nullptr;
}

static CustomSticker* GetCustomStickerByGroupAndIndex(void* groupName, int index)
{
    if (index < 0)
        return nullptr;

    CustomStickerCategory* category = FindCategoryByManagedString(groupName);
    if (!category)
        return nullptr;

    for (CustomSticker& sticker : g_stickers)
    {
        if (sticker.gameIndex == index && sticker.categoryKey == category->key)
            return &sticker;
    }

    return nullptr;
}

static CustomSticker* GetCustomStickerByManagedSticker(void* managedSticker)
{
    if (!managedSticker)
        return nullptr;

    for (CustomSticker& sticker : g_stickers)
    {
        if (sticker.managedSticker == managedSticker)
            return &sticker;
    }

    return nullptr;
}

static CustomStickerCategory* FindCategoryByGroupObject(void* group)
{
    if (!group)
        return nullptr;

    for (auto& category : g_categories)
    {
        if (category.managedGroup == group)
            return &category;
    }

    if (!g_caseStickerGroupClass || g_caseStickerGroupFields.name < 0)
        return nullptr;

    return FindCategoryByManagedString(GetField<void*>(group, g_caseStickerGroupFields.name));
}

static bool IsCustomGroupObject(void* group)
{
    return FindCategoryByGroupObject(group) != nullptr;
}

static void SetTmpText(void* tmpTextObj, const std::string& value)
{
    if (!tmpTextObj || !g_tmpSetTextMethod || !g_il2cpp_runtime_invoke)
        return;

    GcThreadGuard guard;

    void* managedValue = NewManagedString(value);
    if (!managedValue)
        return;

    void* args[1] = { managedValue };
    Il2CppException* exc = nullptr;
    g_il2cpp_runtime_invoke(g_tmpSetTextMethod, tmpTextObj, args, &exc);

    if (exc)
        Log("TMP_Text.set_text threw while patching custom sticker UI.");
}

static void PatchCurrentStickerGroupUi(void* caseModUi)
{
    if (!caseModUi || !g_caseModUIClass || !HasAnyManagedCategory())
        return;

    if (!g_caseModUiFields.available())
        return;

    int currentIndex = GetField<int>(caseModUi, g_caseModUiFields.currentStickerGroupIndex, -1);
    void* groups = GetField<void*>(caseModUi, g_caseModUiFields.filteredStickerGroups);

    if (!groups || currentIndex < 0 || (uintptr_t)currentIndex >= ArrayLength(groups))
        return;

    void** groupData = ArrayDataRef(groups);
    void* currentGroup = groupData ? groupData[currentIndex] : nullptr;
    CustomStickerCategory* category = FindCategoryByGroupObject(currentGroup);

    if (!category)
        return;

    SetTmpText(GetField<void*>(caseModUi, g_caseModUiFields.currentStickerGroupName), category->name);

    LOG_ONCE("Patched custom sticker category UI text.");
}

static void PatchCustomGroupFallbacksFromBase(void* baseArr)
{
    if (!baseArr || !HasAnyManagedCategory() || !g_caseStickerGroupClass)
        return;

    GcThreadGuard guard;

    const CaseStickerGroupFields& groupFields = g_caseStickerGroupFields;
    const CaseStickerFields& stickerFields = g_caseStickerFields;

    void* fallbackSprite = nullptr;
    void* fallbackStickerTextureRef = nullptr;

    uintptr_t groupCount = ArrayLength(baseArr);
    void** groupData = ArrayDataRef(baseArr);

    for (uintptr_t g = 0; g < groupCount; ++g)
    {
        void* group = groupData ? groupData[g] : nullptr;

        if (!group || IsCustomGroupObject(group))
            continue;

        if (!fallbackSprite && groupFields.image >= 0)
            fallbackSprite = GetField<void*>(group, groupFields.image);

        // Borrow any stock AssetReferenceTexture as a non-null placeholder.
        // The real runtime texture is supplied by the custom hooks.
        if (!fallbackStickerTextureRef && groupFields.stickers >= 0 && stickerFields.texture >= 0)
        {
            void* stickerArray = GetField<void*>(group, groupFields.stickers);
            uintptr_t stickerCount = ArrayLength(stickerArray);
            void** stickerData = ArrayDataRef(stickerArray);

            for (uintptr_t s = 0; s < stickerCount; ++s)
            {
                void* stockSticker = stickerData ? stickerData[s] : nullptr;
                if (!stockSticker)
                    continue;

                fallbackStickerTextureRef = GetField<void*>(stockSticker, stickerFields.texture);
                if (fallbackStickerTextureRef)
                    break;
            }
        }

        if (fallbackSprite && fallbackStickerTextureRef)
            break;
    }

    int patchedImages = 0;
    int patchedTextures = 0;

    for (const CustomStickerCategory& category : g_categories)
    {
        void* group = category.managedGroup;
        if (!group)
            continue;

        if (fallbackSprite && groupFields.image >= 0 && !GetField<void*>(group, groupFields.image))
        {
            SetField<void*>(group, groupFields.image, fallbackSprite);
            patchedImages++;
        }

        if (!fallbackStickerTextureRef || groupFields.stickers < 0 || stickerFields.texture < 0)
            continue;

        void* customStickerArray = GetField<void*>(group, groupFields.stickers);
        uintptr_t customStickerCount = ArrayLength(customStickerArray);
        void** customStickerData = ArrayDataRef(customStickerArray);

        for (uintptr_t i = 0; i < customStickerCount; ++i)
        {
            void* customSticker = customStickerData ? customStickerData[i] : nullptr;
            if (!customSticker)
                continue;

            if (!GetField<void*>(customSticker, stickerFields.texture))
            {
                SetField<void*>(customSticker, stickerFields.texture, fallbackStickerTextureRef);
                patchedTextures++;
            }
        }
    }

    if (patchedImages > 0 || patchedTextures > 0)
    {
        LOG_ONCE("Custom sticker fallback assets patched: " +
            std::to_string(patchedImages) + " group image(s), " +
            std::to_string(patchedTextures) + " sticker reference(s).");
    }
}

// Replaces obj.<field> (a CaseStickerGroup[]) with a copy that also contains any
// missing custom groups, GC-pins the new array so it survives collections, and
// returns how many groups were added (0 if nothing changed).
static uintptr_t AppendGroupsToArrayField(void* obj, int fieldOffset, uintptr_t* outOldCount = nullptr)
{
    if (!obj || fieldOffset < 0)
        return 0;

    void* oldArr = GetField<void*>(obj, fieldOffset);
    uintptr_t oldCount = oldArr ? ArrayLength(oldArr) : 0;

    if (outOldCount)
        *outOldCount = oldCount;

    void* newArr = nullptr;
    if (!AppendMissingCustomGroups(oldArr, &newArr))
        return 0;

    SetField<void*>(obj, fieldOffset, newArr);

    if (g_il2cpp_gchandle_new)
        g_il2cpp_gchandle_new(newArr, false);

    return ArrayLength(newArr) - oldCount;
}

// Inject all custom groups into CustomCaseManager.StickerGroups[]. Placement and
// save-restore use this array to resolve group/index pairs.
static void InjectCustomGroupsIntoManager(void* managerObj)
{
    if (!managerObj || !HasAnyManagedCategory() ||
        !g_caseStickerGroupClass || !g_il2cpp_array_new)
        return;

    GcThreadGuard guard;

    if (g_customCaseManagerFields.stickerGroups < 0)
    {
        Log("CustomCaseManager.StickerGroups offset not found.");
        return;
    }

    uintptr_t oldCount = 0;
    uintptr_t added = AppendGroupsToArrayField(
        managerObj, g_customCaseManagerFields.stickerGroups, &oldCount);

    if (added == 0)
        return;

    Log("Injected custom groups into CustomCaseManager.StickerGroups (was " +
        std::to_string((unsigned long long)oldCount) + ", added " +
        std::to_string((unsigned long long)added) + ").");
}

// The game builds a fresh CustomCaseManager each time a save loads, so seeding
// and injection must re-run per instance — not once per process.
static void* g_setupManager = nullptr;

static void EnsureManagerSetup(void* managerObj)
{
    if (!managerObj || managerObj == g_setupManager)
        return;
    if (!HasAnyManagedCategory())
        return;

    g_setupManager = managerObj;
    SeedLoadedStickerCache(managerObj);
    InjectCustomGroupsIntoManager(managerObj);
}

static void EnsureManagerSetupFromSingleton()
{
    if (!g_customCaseManagerGetMethod || !g_il2cpp_runtime_invoke)
        return;

    Il2CppException* exc = nullptr;
    Il2CppObject* mgr =
        g_il2cpp_runtime_invoke(g_customCaseManagerGetMethod, nullptr, nullptr, &exc);

    if (!exc && mgr)
        EnsureManagerSetup(mgr);
}

// =====================================================
// Hooks
// =====================================================

// Build lazily on the first picker query — UI/main thread with the GPU up. Doing this
// during early Bootstrap uploaded white textures.
static void EnsureStickersBuilt()
{
    static bool building = false;
    static bool tried = false;

    if (g_categoriesBuilt || tried || building)
        return;

    building = true;
    tried = true;
    Log("EnsureStickersBuilt: building textures on first runtime sticker request.");
    BuildStickerTextures();
    BuildManagedStickerGroups();
    building = false;
}

static void* Hook_GetFilteredStickerGroups(void* methodInfo)
{
    EnsureStickersBuilt();

    void* baseArr =
        g_getFilteredStickerGroups_orig
        ? g_getFilteredStickerGroups_orig(methodInfo)
        : nullptr;

    if (!HasAnyManagedCategory() || !g_caseStickerGroupClass || !g_il2cpp_array_new)
        return baseArr;

    GcThreadGuard guard;

    EnsureManagerSetupFromSingleton();
    PatchCustomGroupFallbacksFromBase(baseArr);

    uintptr_t baseCount = baseArr ? ArrayLength(baseArr) : 0;

    void* newArr = nullptr;
    if (!AppendMissingCustomGroups(baseArr, &newArr))
        return baseArr;

    LOG_ONCE("GetFilteredStickerGroups: appended " +
        std::to_string((unsigned long long)(ArrayLength(newArr) - baseCount)) +
        " custom group(s) (base groups: " +
        std::to_string((unsigned long long)baseCount) + ").");

    return newArr;
}

static bool AnyStickerHasId(const std::string& id)
{
    for (const CustomSticker& sticker : g_stickers)
    {
        if (sticker.id == id)
            return true;
    }

    return false;
}

// CaseModUI.GetLocalisedString(string) -> string
static void* Hook_GetLocalisedString(void* input, void* methodInfo)
{
    std::string key = ManagedStringToUtf8(input);

    // The sticker UI can ask either for the raw group id or for
    // StickerGroupName_<group>. Return the folder/category name directly.
    if (CustomStickerCategory* category = FindCategoryByGroupKey(key))
    {
        LOG_ONCE("GetLocalisedString: resolved custom group name.");

        GcThreadGuard guard;
        return NewManagedString(category->name);
    }

    // Custom names aren't in the loc table; return the id, not a [missing]
    // placeholder. Some paths pass StickerName_<id>, others the raw id — try
    // the stripped form first, then the raw key, same as before.
    static const std::string stickerPrefix = "StickerName_";
    if (key.size() > stickerPrefix.size() &&
        key.compare(0, stickerPrefix.size(), stickerPrefix) == 0)
    {
        std::string stickerId = key.substr(stickerPrefix.size());

        if (AnyStickerHasId(stickerId))
        {
            GcThreadGuard guard;
            return NewManagedString(stickerId);
        }
    }

    if (AnyStickerHasId(key))
    {
        GcThreadGuard guard;
        return NewManagedString(key);
    }

    return g_getLocalisedString_orig
        ? g_getLocalisedString_orig(input, methodInfo)
        : nullptr;
}

static void* FindOurLoadedFor(void* sticker)
{
    for (const CustomSticker& s : g_stickers)
    {
        if (s.managedSticker == sticker)
            return s.loadedSticker;
    }

    return nullptr;
}

static CustomSticker* GetStickerFromIndexedSticker(void* indexedSticker)
{
    if (!indexedSticker)
        return nullptr;

    void* caseSticker = *(void**)((unsigned char*)indexedSticker + 0x0);
    return GetCustomStickerByManagedSticker(caseSticker);
}

// CustomCaseManager.HasLoadedSticker(CaseSticker, out LoadedSticker) -> bool
static bool Hook_HasLoadedSticker(void* self, void* sticker, void** outLoaded, void* methodInfo)
{
    EnsureStickersBuilt();
    EnsureManagerSetup(self);

    void* ours = FindOurLoadedFor(sticker);

    if (ours)
    {
        if (outLoaded)
            *outLoaded = ours;

        LOG_ONCE("HasLoadedSticker: served custom LoadedSticker (thumbnail path uses it).");

        return true;
    }

    return g_hasLoadedSticker_orig
        ? g_hasLoadedSticker_orig(self, sticker, outLoaded, methodInfo)
        : false;
}
// Inject cachedImage before the original coroutine runs, keeping a real IEnumerator so
// PopulateStickers can finish and hide the loading state.
static void* Hook_IndexedSticker_GrabTexture(void* self, void* methodInfo)
{
    CustomSticker* sticker = GetStickerFromIndexedSticker(self);

    if (sticker && sticker->texture)
    {
        // IndexedSticker layout: caseSticker @0x0, allowColour @0x8, cachedImage @0x10.
        *(bool*)((unsigned char*)self + 0x8) = false;
        *(void**)((unsigned char*)self + 0x10) = sticker->texture;

        LOG_ONCE("IndexedSticker.GrabTexture: supplied cachedImage for custom sticker.");
    }

    // Return the original IEnumerator; null can leave the picker stuck in loading.
    return g_indexedStickerGrabTexture_orig
        ? g_indexedStickerGrabTexture_orig(self, methodInfo)
        : nullptr;
}

static void* Hook_IndexedSticker_get_name(void* self, void* methodInfo)
{
    if (CustomSticker* sticker = GetStickerFromIndexedSticker(self))
    {
        LOG_ONCE("IndexedSticker.name: resolved custom sticker name.");
        return NewManagedString(sticker->id);
    }

    return g_indexedStickerGetName_orig
        ? g_indexedStickerGetName_orig(self, methodInfo)
        : nullptr;
}

static bool Hook_IndexedSticker_get_isBranded(void* self, void* methodInfo)
{
    if (GetStickerFromIndexedSticker(self))
    {
        // Full-colour PNGs must skip the monochrome tint path.
        LOG_ONCE("IndexedSticker.isBranded: forced full-colour custom sticker path.");
        return true;
    }

    return g_indexedStickerGetIsBranded_orig
        ? g_indexedStickerGetIsBranded_orig(self, methodInfo)
        : false;
}

static void Hook_UpdateStickerScroller(void* self, void* methodInfo)
{
    if (g_updateStickerScroller_orig)
        g_updateStickerScroller_orig(self, methodInfo);

    // Fires after the scroller rebuilds, when CurrentStickerGroupIndex is valid —
    // this is the trigger that reliably fills the category header for our group.
    PatchCurrentStickerGroupUi(self);
}

static void Hook_SetStickerGroup(void* self, void* groupId, void* methodInfo)
{
    if (g_setStickerGroup_orig)
        g_setStickerGroup_orig(self, groupId, methodInfo);

    // Write the category header text — the game leaves it empty for our group.
    PatchCurrentStickerGroupUi(self);
}
static void* Hook_GetTextureByType(void* self, int type, int index, void* customTheme, void* methodInfo)
{
    EnsureStickersBuilt();

    // STICKER == 0; BRUSH/THEME resolve normally.
    if (type == 0 && IsCustomGroupString(customTheme))
    {
        CustomSticker* sticker = GetCustomStickerByGroupAndIndex(customTheme, index);

        if (sticker && sticker->texture)
        {
            LOG_ONCE("GetTextureByType: served custom Texture2D.");
            return sticker->texture;
        }
    }

    return g_getTextureByType_orig
        ? g_getTextureByType_orig(self, type, index, customTheme, methodInfo)
        : nullptr;
}

static void* Hook_GetStickerFromPrim(void* self, int index, void* customTheme, void* methodInfo)
{
    EnsureStickersBuilt();

    if (IsCustomGroupString(customTheme))
    {
        CustomSticker* sticker = GetCustomStickerByGroupAndIndex(customTheme, index);

        if (sticker && sticker->managedSticker)
        {
            LOG_ONCE("GetStickerFromPrim: served custom CaseSticker.");
            return sticker->managedSticker;
        }
    }

    return g_getStickerFromPrim_orig
        ? g_getStickerFromPrim_orig(self, index, customTheme, methodInfo)
        : nullptr;
}

static void* Hook_GetTextureName(void* self, int type, int index, void* group, void* methodInfo)
{
    EnsureStickersBuilt();

    // STICKER == 0.
    if (type == 0 && IsCustomGroupString(group))
    {
        CustomSticker* sticker = GetCustomStickerByGroupAndIndex(group, index);

        if (sticker)
        {
            LOG_ONCE("GetTextureName: served custom texture name.");
            return NewManagedString(sticker->id);
        }
    }

    return g_getTextureName_orig
        ? g_getTextureName_orig(self, type, index, group, methodInfo)
        : nullptr;
}

// Force custom textures into placement paths that bypass IndexedSticker.cachedImage.

typedef void* (*t_AddStickerToUI)(void* self, void* casePrim, void* texture,
    bool isCursor, bool isFromCreate, void* methodInfo);
static t_AddStickerToUI g_addStickerToUI_orig = nullptr;

// Resolves CasePrimitive.groupName/index; used by both the UI-decal and
// hierarchy-placement texture hooks below.
static void* ResolvePlacedStickerTexture(void* casePrim, int& primIndex)
{
    void* groupName = GetField<void*>(casePrim, g_casePrimitiveFields.groupName);
    primIndex = GetField<int>(casePrim, g_casePrimitiveFields.index, -1);

    CustomSticker* sticker = IsCustomGroupString(groupName)
        ? GetCustomStickerByGroupAndIndex(groupName, primIndex)
        : nullptr;

    return sticker ? sticker->texture : nullptr;
}

static void* Hook_AddStickerToUI(void* self, void* casePrim, void* texture,
    bool isCursor, bool isFromCreate, void* methodInfo)
{
    EnsureStickersBuilt();

    int primIndex = -1;
    if (void* customTexture = ResolvePlacedStickerTexture(casePrim, primIndex))
    {
        texture = customTexture;
        LOG_ONCE("AddStickerToUI: forced custom texture for index " +
            std::to_string(primIndex) + ".");
    }

    return g_addStickerToUI_orig
        ? g_addStickerToUI_orig(self, casePrim, texture, isCursor, isFromCreate, methodInfo)
        : nullptr;
}

typedef void (*t_AddStickerToHierarcy)(void* self, void* hier, void* casePrim, int listIndex,
    int layer, void* scale, void* texture, void* methodInfo);
static t_AddStickerToHierarcy g_addStickerToHierarcy_orig = nullptr;

// Placement and save-restore both funnel through here (restore skips AddStickerToUI).
// Vector3 Scale is >8 bytes, so the ABI passes it by pointer — we just forward it.
static void Hook_AddStickerToHierarcy(void* self, void* hier, void* casePrim, int listIndex,
    int layer, void* scale, void* texture, void* methodInfo)
{
    EnsureStickersBuilt();

    int primIndex = -1;
    if (void* customTexture = ResolvePlacedStickerTexture(casePrim, primIndex))
    {
        texture = customTexture;
        LOG_ONCE("AddStickerToHierarcy: forced custom texture for index " +
            std::to_string(primIndex) + ".");
    }

    if (g_addStickerToHierarcy_orig)
        g_addStickerToHierarcy_orig(self, hier, casePrim, listIndex, layer, scale, texture, methodInfo);
}

// Screenshot mode has its own sticker cache, so fill it with decoded PNG textures.
typedef void (*t_SS_LoadStickers)(void* self, void* methodInfo);
typedef void (*t_SS_LoadBufferedItems)(void* self, void* methodInfo);

static t_SS_LoadStickers g_ssLoadStickers_orig = nullptr;
static t_SS_LoadBufferedItems g_ssLoadBufferedItems_orig = nullptr;

static void EnsureScreenshotStickerGroups(void* screenshotMenu)
{
    if (!screenshotMenu || !HasAnyManagedCategory() ||
        !g_caseStickerGroupClass || !g_il2cpp_array_new)
        return;

    if (!ResolveScreenshotMenuFields() || !g_screenshotMenuFields.groupsAvailable())
        return;

    GcThreadGuard guard;

    PatchCustomGroupFallbacksFromBase(
        GetField<void*>(screenshotMenu, g_screenshotMenuFields.allStickers));

    if (AppendGroupsToArrayField(screenshotMenu, g_screenshotMenuFields.allStickers) > 0)
        LOG_ONCE("ScreenshotMenu: appended custom sticker group(s).");
}

static CustomSticker* GetCustomStickerFromCaseSticker(void* caseSticker)
{
    if (!caseSticker)
        return nullptr;

    CustomSticker* byObject = GetCustomStickerByManagedSticker(caseSticker);
    if (byObject)
        return byObject;

    void* groupName = GetField<void*>(caseSticker, g_caseStickerFields.group);
    int index = GetField<int>(caseSticker, g_caseStickerFields.index, -1);

    return GetCustomStickerByGroupAndIndex(groupName, index);
}

static void FillScreenshotStickerTextures(void* screenshotMenu)
{
    if (!screenshotMenu || !HasAnyManagedCategory())
        return;

    if (!ResolveScreenshotMenuFields() || !g_screenshotMenuFields.texturesAvailable())
        return;

    void* list = GetField<void*>(screenshotMenu, g_screenshotMenuFields.currentStickers);
    void* textureArray = GetField<void*>(screenshotMenu, g_screenshotMenuFields.stickerTextures);
    if (!list || !textureArray)
        return;

    int count = *(int*)((unsigned char*)list + 0x18);
    void* items = *(void**)((unsigned char*)list + 0x10);
    void** stickerData = items ? ArrayDataRef(items) : nullptr;
    void** textureData = ArrayDataRef(textureArray);
    int textureCount = (int)ArrayLength(textureArray);

    if (!stickerData || !textureData || count <= 0 || textureCount <= 0)
        return;

    int patched = 0;
    for (int i = 0; i < count && i < textureCount; ++i)
    {
        CustomSticker* sticker = GetCustomStickerFromCaseSticker(stickerData[i]);
        if (sticker && sticker->texture)
        {
            textureData[i] = sticker->texture;
            patched++;
        }
    }

    if (patched > 0)
        LOG_ONCE("ScreenshotMenu: filled custom sticker texture cache.");
}

static void Hook_SS_LoadStickers(void* self, void* methodInfo)
{
    EnsureStickersBuilt();
    EnsureManagerSetupFromSingleton();

    if (g_ssLoadStickers_orig)
        g_ssLoadStickers_orig(self, methodInfo);

    EnsureScreenshotStickerGroups(self);
}

static void Hook_SS_LoadBufferedItems(void* self, void* methodInfo)
{
    EnsureStickersBuilt();
    EnsureManagerSetupFromSingleton();
    EnsureScreenshotStickerGroups(self);
    FillScreenshotStickerTextures(self);

    if (g_ssLoadBufferedItems_orig)
        g_ssLoadBufferedItems_orig(self, methodInfo);
}

// --- Hook installation ---

// Shared core for HookMethod/HookNestedMethod: both end up with a resolved
// Il2CppClass* and only differ in how they got there and what label to log.
static bool InstallHookOnClass(Il2CppClass* klass, const std::string& label,
    const char* method, int argc, void* detour, void** orig)
{
    if (!klass)
    {
        Log("Hook skipped, class not found: " + label);
        return false;
    }

    const Il2CppMethodInfo* m =
        g_il2cpp_class_get_method_from_name(klass, method, argc);

    if (!m)
    {
        Log("Hook skipped, method not found: " + label + "." + method);
        return false;
    }

    // The native code pointer is the first field of Il2CppMethodInfo.
    void* target = *(void**)m;

    if (!target)
    {
        Log("Hook skipped, null pointer: " + label + "." + method);
        return false;
    }

    if (!g_xplCreateHook(target, detour, orig))
    {
        Log("XPL_CreateHook failed: " + label + "." + method);
        return false;
    }

    Log("Hooked " + label + "." + method + " (via XPL).");
    return true;
}

static bool HookMethod(const char* ns, const char* cls, const char* method,
    int argc, void* detour, void** orig)
{
    return InstallHookOnClass(FindClass(ns, cls), cls, method, argc, detour, orig);
}

static bool HookNestedMethod(const char* parentNs, const char* parentCls,
    const char* nestedCls, const char* method, int argc, void* detour, void** orig)
{
    Il2CppClass* parent = FindClass(parentNs, parentCls);

    if (!parent)
    {
        Log(std::string("Nested hook skipped, parent class not found: ") + parentCls);
        return false;
    }

    Il2CppClass* nested = ResolveNestedClass(parent, nestedCls);
    std::string label = std::string(parentCls) + "." + nestedCls;

    if (!nested)
    {
        Log("Nested hook skipped, nested class not found: " + label);
        return false;
    }

    return InstallHookOnClass(nested, label, method, argc, detour, orig);
}

static void InstallHooks()
{
    HMODULE xpl = GetModuleHandleA("version.dll");

    g_xplCreateHook =
        xpl ? (XPL_CreateHookFn)GetProcAddress(xpl, "XPL_CreateHook") : nullptr;

    if (!g_xplCreateHook)
    {
        Log("XPL_CreateHook export not found; is PCBS2.XPL up to date?");
        return;
    }

    HookMethod("", "CaseModUI", "GetFilteredStickerGroups", 0,
        (void*)Hook_GetFilteredStickerGroups, (void**)&g_getFilteredStickerGroups_orig);

    HookMethod("", "CaseModUI", "GetLocalisedString", 1,
        (void*)Hook_GetLocalisedString, (void**)&g_getLocalisedString_orig);

    HookMethod("", "CustomCaseManager", "HasLoadedSticker", 2,
        (void*)Hook_HasLoadedSticker, (void**)&g_hasLoadedSticker_orig);
    HookNestedMethod("", "CaseModUI", "IndexedSticker", "GrabTexture", 0,
        (void*)Hook_IndexedSticker_GrabTexture, (void**)&g_indexedStickerGrabTexture_orig);

    HookNestedMethod("", "CaseModUI", "IndexedSticker", "get_name", 0,
        (void*)Hook_IndexedSticker_get_name, (void**)&g_indexedStickerGetName_orig);

    HookNestedMethod("", "CaseModUI", "IndexedSticker", "get_isBranded", 0,
        (void*)Hook_IndexedSticker_get_isBranded, (void**)&g_indexedStickerGetIsBranded_orig);

    HookMethod("", "CaseModUI", "UpdateStickerScroller", 0,
        (void*)Hook_UpdateStickerScroller, (void**)&g_updateStickerScroller_orig);

    HookMethod("", "CaseModUI", "SetStickerGroup", 1,
        (void*)Hook_SetStickerGroup, (void**)&g_setStickerGroup_orig);
    HookMethod("", "CustomCaseManager", "GetTextureByType", 3,
        (void*)Hook_GetTextureByType, (void**)&g_getTextureByType_orig);

    HookMethod("", "CustomCaseManager", "GetStickerFromPrim", 2,
        (void*)Hook_GetStickerFromPrim, (void**)&g_getStickerFromPrim_orig);

    HookMethod("", "CustomCaseManager", "GetTextureName", 3,
        (void*)Hook_GetTextureName, (void**)&g_getTextureName_orig);

    HookMethod("", "CaseCustomisation", "AddStickerToUI", 4,
        (void*)Hook_AddStickerToUI, (void**)&g_addStickerToUI_orig);

    HookMethod("", "CaseCustomisation", "AddStickerToHierarcy", 6,
        (void*)Hook_AddStickerToHierarcy, (void**)&g_addStickerToHierarcy_orig);

    HookMethod("", "ScreenshotMenu", "LoadStickers", 0,
        (void*)Hook_SS_LoadStickers, (void**)&g_ssLoadStickers_orig);

    HookMethod("", "ScreenshotMenu", "LoadBufferedItems", 0,
        (void*)Hook_SS_LoadBufferedItems, (void**)&g_ssLoadBufferedItems_orig);
}

// --- Utilities: paths, files, logging ---

static std::string CombinePath(const std::string& a, const std::string& b)
{
    if (a.empty())
        return b;

    char last = a[a.length() - 1];

    if (last == '\\' || last == '/')
        return a + b;

    return a + "\\" + b;
}

static void Log(const std::string& text)
{
    std::string line = "[CustomStickerImporter] " + text + "\r\n";
    OutputDebugStringA(line.c_str());

    if (g_logFile != INVALID_HANDLE_VALUE)
    {
        DWORD written = 0;
        WriteFile(g_logFile, line.c_str(), (DWORD)line.size(), &written, nullptr);
        FlushFileBuffers(g_logFile);
    }
}

// Logs 'text' the first time this is called for a given flag, then stays silent.
// Used throughout the hooks to avoid spamming the log every frame/query.
static void LogOnce(bool& flag, const std::string& text)
{
    if (flag)
        return;

    flag = true;
    Log(text);
}

static bool DirectoryExists(const std::string& path)
{
    DWORD attr = GetFileAttributesA(path.c_str());
    return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY);
}

static void EnsureDirectory(const std::string& path)
{
    if (!DirectoryExists(path))
        CreateDirectoryA(path.c_str(), nullptr);
}

// Case-insensitive comparison key (also doubles as lower-casing helper).
static std::string NormalizeKey(std::string value)
{
    for (char& c : value)
        c = (char)tolower((unsigned char)c);

    return value;
}

static std::string GetExtension(const std::string& path)
{
    size_t dot = path.find_last_of('.');

    if (dot == std::string::npos)
        return "";

    return NormalizeKey(path.substr(dot));
}

static std::string GetFileNameWithoutExtension(const std::string& path)
{
    size_t slash = path.find_last_of("\\/");
    size_t start = slash == std::string::npos ? 0 : slash + 1;

    size_t dot = path.find_last_of('.');

    if (dot == std::string::npos || dot < start)
        dot = path.length();

    return path.substr(start, dot - start);
}

static bool ReadFileBytes(const std::string& path, std::vector<unsigned char>& out)
{
    HANDLE file = CreateFileA(
        path.c_str(),
        GENERIC_READ,
        FILE_SHARE_READ,
        nullptr,
        OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL,
        nullptr
    );

    if (file == INVALID_HANDLE_VALUE)
        return false;

    LARGE_INTEGER size;
    if (!GetFileSizeEx(file, &size) || size.QuadPart <= 0)
    {
        CloseHandle(file);
        return false;
    }

    if (size.QuadPart > 50 * 1024 * 1024)
    {
        CloseHandle(file);
        return false;
    }

    out.resize((size_t)size.QuadPart);

    DWORD read = 0;
    BOOL ok = ReadFile(
        file,
        &out[0],
        (DWORD)out.size(),
        &read,
        nullptr
    );

    CloseHandle(file);

    if (!ok || read != out.size())
    {
        out.clear();
        return false;
    }

    return true;
}

static void InitLog()
{
    std::string logPath = CombinePath(g_addonDir, "CustomStickerImporter.log");

    g_logFile = CreateFileA(
        logPath.c_str(),
        GENERIC_WRITE,
        FILE_SHARE_READ,
        nullptr,
        CREATE_ALWAYS,
        FILE_ATTRIBUTE_NORMAL,
        nullptr
    );
}

static bool IsDotDirectoryName(const char* name)
{
    return !name || strcmp(name, ".") == 0 || strcmp(name, "..") == 0;
}

static std::string MakeStableStickerId(const std::string& category, const std::string& id)
{
    std::string stable = category + "/" + id;

    for (size_t i = 0; i < stable.size(); ++i)
    {
        char& c = stable[i];
        if (c == '\r' || c == '\n' || c == '=')
            c = '_';
    }

    return stable;
}

static void EnsureCategoryKnown(const std::string& categoryName)
{
    if (CategoryKnown(categoryName))
        return;

    CustomStickerCategory category;
    category.name = categoryName;
    category.key = NormalizeKey(categoryName);
    g_categories.push_back(category);
}

static int LoadPngsFromDirectory(const std::string& directory, const std::string& categoryName)
{
    std::string searchPath = CombinePath(directory, "*.*");

    WIN32_FIND_DATAA findData;
    HANDLE findHandle = FindFirstFileA(searchPath.c_str(), &findData);

    if (findHandle == INVALID_HANDLE_VALUE)
        return 0;

    std::vector<CustomSticker> found;

    do
    {
        if (findData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
            continue;

        std::string fileName = findData.cFileName;
        std::string fullPath = CombinePath(directory, fileName);

        if (GetExtension(fullPath) != ".png")
            continue;

        CustomSticker sticker;
        sticker.id = GetFileNameWithoutExtension(fullPath);
        sticker.categoryKey = NormalizeKey(categoryName);
        sticker.stableId = MakeStableStickerId(categoryName, sticker.id);

        if (!ReadFileBytes(fullPath, sticker.bytes))
        {
            Log("Failed to read PNG: " + fullPath);
            continue;
        }

        if (!ReadPngSize(sticker.bytes, sticker.width, sticker.height))
        {
            Log("Ignored invalid PNG: " + fullPath);
            continue;
        }

        Log("Loaded PNG: " + fullPath + " -> category '" + categoryName +
            "', sticker '" + sticker.id + "' size=" +
            std::to_string(sticker.width) + "x" + std::to_string(sticker.height));

        found.push_back(std::move(sticker));

    } while (FindNextFileA(findHandle, &findData));

    FindClose(findHandle);

    if (found.empty())
        return 0;

    EnsureCategoryKnown(categoryName);

    for (CustomSticker& sticker : found)
        g_stickers.push_back(std::move(sticker));

    return (int)found.size();
}

static void LoadStickerFiles()
{
    g_stickers.clear();
    g_categories.clear();
    g_categoriesBuilt = false;

    EnsureDirectory(CombinePath(g_gameDir, "addons"));
    EnsureDirectory(g_addonDir);

    Log("Sticker root folder: " + g_addonDir);

    int rootCount = LoadPngsFromDirectory(g_addonDir, CSI_ROOT_CATEGORY_NAME);

    std::vector<std::string> folderNames;
    std::string searchPath = CombinePath(g_addonDir, "*.*");

    WIN32_FIND_DATAA findData;
    HANDLE findHandle = FindFirstFileA(searchPath.c_str(), &findData);

    if (findHandle != INVALID_HANDLE_VALUE)
    {
        do
        {
            if (!(findData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
                continue;

            if (IsDotDirectoryName(findData.cFileName))
                continue;

            folderNames.push_back(findData.cFileName);

        } while (FindNextFileA(findHandle, &findData));

        FindClose(findHandle);
    }

    std::sort(folderNames.begin(), folderNames.end(),
        [](const std::string& a, const std::string& b)
        {
            return NormalizeKey(a) < NormalizeKey(b);
        });

    int folderStickerCount = 0;

    for (size_t i = 0; i < folderNames.size(); ++i)
    {
        const std::string& folderName = folderNames[i];
        std::string folderPath = CombinePath(g_addonDir, folderName);
        folderStickerCount += LoadPngsFromDirectory(folderPath, folderName);
    }

    const std::string rootKey = NormalizeKey(CSI_ROOT_CATEGORY_NAME);

    std::sort(g_categories.begin(), g_categories.end(),
        [&rootKey](const CustomStickerCategory& a, const CustomStickerCategory& b)
        {
            bool aRoot = a.key == rootKey;
            bool bRoot = b.key == rootKey;
            if (aRoot != bRoot)
                return aRoot;
            return a.key < b.key;
        });

    std::sort(g_stickers.begin(), g_stickers.end(),
        [](const CustomSticker& a, const CustomSticker& b)
        {
            if (a.categoryKey != b.categoryKey)
                return a.categoryKey < b.categoryKey;
            return NormalizeKey(a.id) < NormalizeKey(b.id);
        });

    Log("Total custom sticker categories loaded: " + std::to_string(g_categories.size()) +
        ", stickers: " + std::to_string(g_stickers.size()) +
        " (root: " + std::to_string(rootCount) +
        ", folders: " + std::to_string(folderStickerCount) + ").");
}

// Stable index map: existing placed stickers must keep their category/index pair.
static std::string IndexMapPath()
{
    return CombinePath(g_addonDir, "StickerRegistry.txt");
}

static bool WriteTextFile(const std::string& path, const std::string& content)
{
    HANDLE file = CreateFileA(path.c_str(), GENERIC_WRITE, 0, nullptr,
        CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return false;

    DWORD written = 0;
    BOOL ok = WriteFile(file, content.data(), (DWORD)content.size(), &written, nullptr);
    CloseHandle(file);
    return ok && written == content.size();
}

static std::string Trim(const std::string& s)
{
    size_t a = s.find_first_not_of(" \t");
    if (a == std::string::npos)
        return "";
    size_t b = s.find_last_not_of(" \t");
    return s.substr(a, b - a + 1);
}

static std::string PadIndex(int index)
{
    std::string s = std::to_string(index);
    if (s.size() < 3)
        s = std::string(3 - s.size(), '0') + s;
    return s;
}

static void AssignStableIndices()
{
    struct IndexEntry { std::string id; int index; };
    std::vector<IndexEntry> entries;
    int maxIndex = -1;

    std::vector<unsigned char> raw;
    bool fileExisted = ReadFileBytes(IndexMapPath(), raw);
    if (fileExisted)
    {
        std::string text(raw.begin(), raw.end());
        size_t pos = 0;
        while (pos < text.size())
        {
            size_t eol = text.find('\n', pos);
            std::string line = (eol == std::string::npos)
                ? text.substr(pos) : text.substr(pos, eol - pos);
            pos = (eol == std::string::npos) ? text.size() : eol + 1;

            if (!line.empty() && line.back() == '\r')
                line.pop_back();

            size_t eq = line.find('=');
            if (eq == std::string::npos)
                continue;

            std::string left = Trim(line.substr(0, eq));
            std::string id = Trim(line.substr(eq + 1));
            if (left.empty() || id.empty())
                continue;

            int idx = 0;
            bool neg = false;
            for (char c : left)
            {
                if (c == '-') neg = true;
                else if (c >= '0' && c <= '9') idx = idx * 10 + (c - '0');
            }
            if (neg) idx = -idx;

            entries.push_back({ id, idx });
            if (idx > maxIndex)
                maxIndex = idx;
        }
    }

    const std::string rootKey = NormalizeKey(CSI_ROOT_CATEGORY_NAME);

    bool dirty = false;
    for (auto& sticker : g_stickers)
    {
        int found = -1;
        bool foundByStableId = false;

        for (auto& e : entries)
        {
            if (e.id == sticker.stableId)
            {
                found = e.index;
                foundByStableId = true;
                break;
            }

            // Migration path for old builds where root stickers were stored only by filename.
            if (sticker.categoryKey == rootKey && e.id == sticker.id)
                found = e.index;
        }

        if (found < 0)
        {
            found = ++maxIndex;
            entries.push_back({ sticker.stableId, found });
            dirty = true;
        }
        else if (!foundByStableId)
        {
            entries.push_back({ sticker.stableId, found });
            dirty = true;
        }

        sticker.gameIndex = found;
    }

    if (dirty || !fileExisted)
    {
        std::sort(entries.begin(), entries.end(),
            [](const IndexEntry& a, const IndexEntry& b) { return a.index < b.index; });

        std::string out;
        for (auto& e : entries)
            out += PadIndex(e.index) + " = " + e.id + "\r\n";

        if (WriteTextFile(IndexMapPath(), out))
            Log("Sticker index map saved: " + std::to_string(entries.size()) + " entry(ies).");
    }
}

// =====================================================
// Addon lifecycle (exports + DllMain)
// =====================================================

extern "C" __declspec(dllexport)
const char* XPL_GetName()
{
    return "CustomStickerImporter";
}

extern "C" __declspec(dllexport)
const char* XPL_GetVersion()
{
    return "1.0.0";
}

extern "C" __declspec(dllexport)
bool XPL_Initialize(const char* gameDir)
{
    if (!gameDir || !gameDir[0])
        return false;

    g_gameDir = gameDir;
    g_addonDir = CombinePath(g_gameDir, "addons\\CustomStickerImporter");
    EnsureDirectory(CombinePath(g_gameDir, "addons"));
    EnsureDirectory(g_addonDir);

    InitLog();

    Log("Initializing...");
    Log("GameDir: " + g_gameDir);

    LoadStickerFiles();
    AssignStableIndices();

    if (!InitIl2Cpp())
    {
        Log("IL2CPP init failed. Stickers were loaded as files, but no textures were created.");
        return true;
    }

    // Textures/group are built lazily on first picker query (main thread), not here.
    InstallHooks();

    Log("Initialized.");
    return true;
}

extern "C" __declspec(dllexport)
void XPL_Tick()
{
    // No longer used: injection happens via the GetFilteredStickerGroups hook.
    // Kept as a no-op so the XPL loader's CSI_Tick lookup stays satisfied.
}

extern "C" __declspec(dllexport)
void XPL_Shutdown()
{
    Log("Shutdown.");

    // Hooks belong to PCBS2.XPL and live for the process lifetime; nothing to tear down.

    g_stickers.clear();

    if (g_logFile != INVALID_HANDLE_VALUE)
    {
        CloseHandle(g_logFile);
        g_logFile = INVALID_HANDLE_VALUE;
    }
}

BOOL APIENTRY DllMain(HMODULE hModule, DWORD reason, LPVOID)
{
    if (reason == DLL_PROCESS_ATTACH)
    {
        DisableThreadLibraryCalls(hModule);
    }

    return TRUE;
}