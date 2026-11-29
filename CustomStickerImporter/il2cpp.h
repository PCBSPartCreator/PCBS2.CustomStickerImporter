#pragma once

#include <windows.h>
#include <string>
#include <cstdint>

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

// Exports of GameAssembly.dll. Everything below "optional" may be null.
struct Il2CppApi
{
    Il2CppDomain* (*domain_get)();
    const Il2CppAssembly** (*domain_get_assemblies)(Il2CppDomain*, size_t*);
    const Il2CppImage* (*assembly_get_image)(const Il2CppAssembly*);
    Il2CppClass* (*class_from_name)(const Il2CppImage*, const char*, const char*);
    const Il2CppMethodInfo* (*class_get_method_from_name)(Il2CppClass*, const char*, int);
    Il2CppFieldInfo* (*class_get_field_from_name)(Il2CppClass*, const char*);
    size_t (*field_get_offset)(Il2CppFieldInfo*);
    Il2CppObject* (*object_new)(Il2CppClass*);
    void* (*array_new)(Il2CppClass*, uintptr_t);
    Il2CppString* (*string_new)(const char*);
    Il2CppObject* (*runtime_invoke)(const Il2CppMethodInfo*, void*, void**, Il2CppException**);
    void (*runtime_object_init)(Il2CppObject*);
    // GC handles are pointer-sized in newer IL2CPP; uintptr_t fits both variants.
    uintptr_t (*gchandle_new)(void*, bool);

    // optional
    Il2CppString* (*string_new_utf16)(const wchar_t*, int32_t);
    void (*gchandle_free)(uintptr_t);
    void (*gc_wbarrier_set_field)(Il2CppObject*, void**, void*);
    Il2CppClass* (*object_get_class)(Il2CppObject*);
    Il2CppClass* (*class_get_nested_types)(Il2CppClass*, void**);
    const char* (*class_get_name)(Il2CppClass*);
    const Il2CppMethodInfo* (*class_get_methods)(Il2CppClass*, void**);
    const char* (*method_get_name)(const Il2CppMethodInfo*);
    uint32_t (*method_get_param_count)(const Il2CppMethodInfo*);
    const Il2CppType* (*method_get_param)(const Il2CppMethodInfo*, uint32_t);
    char* (*type_get_name)(const Il2CppType*);
    void (*free_memory)(void*);
};

extern Il2CppApi il2cpp;

// Game classes, methods and field offsets, resolved by name in InitIl2Cpp.
// Offsets stay -1 when a field is missing; GetField/SetField ignore those.
struct GameLayout
{
    Il2CppClass* texture2D = nullptr;
    Il2CppClass* color32 = nullptr;
    Il2CppClass* sprite = nullptr;
    Il2CppClass* caseSticker = nullptr;
    Il2CppClass* caseStickerGroup = nullptr;
    Il2CppClass* customCaseManager = nullptr;
    Il2CppClass* loadedSticker = nullptr;
    Il2CppClass* caseModUI = nullptr;

    const Il2CppMethodInfo* spriteCreate = nullptr;
    const Il2CppMethodInfo* setHideFlags = nullptr;
    const Il2CppMethodInfo* tmpSetText = nullptr;
    const Il2CppMethodInfo* managerGet = nullptr;

    struct
    {
        int name = -1;
        int index = -1;
        int texture = -1;
        int debugHide = -1;
        int isBranded = -1;
        int overrideNumReq = -1;
        int group = -1;
    } sticker;

    struct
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
    } group;

    struct
    {
        int stickerGroups = -1;
        int stickerList = -1;
    } manager;

    struct
    {
        int texture = -1;
        int references = -1;
        int sticker = -1;
    } loaded;

    struct
    {
        int currentStickerGroupIndex = -1;
        int filteredStickerGroups = -1;
        int currentStickerGroupName = -1;
    } ui;

    // CaseModUI.IndexedSticker is a struct; its methods get a pointer to the
    // unboxed data. Defaults are the known layout, kept if the lookup fails.
    struct
    {
        int caseSticker = 0x0;
        int allowColour = 0x8;
        int cachedImage = 0x10;
    } indexed;

    struct
    {
        int groupName = -1;
        int index = -1;
    } prim;

    struct
    {
        int allStickers = -1;
        int currentStickers = -1;
        int stickerTextures = -1;
    } screenshot;
};

extern GameLayout g_game;

bool InitIl2Cpp();

Il2CppClass* FindClass(const char* nameSpace, const char* name);
Il2CppClass* FindNestedClass(Il2CppClass* parent, const char* name);
int FieldOffset(Il2CppClass* klass, const char* name);

// Exact overload by parameter type names; null if the introspection API is missing.
const Il2CppMethodInfo* FindMethodByTypes(Il2CppClass* klass, const char* name,
    const char* const* types, uint32_t count);
bool IsOverloadAmbiguous(Il2CppClass* klass, const char* name, int argc);

// runtime_invoke that reports managed exceptions as failure.
bool Invoke(const Il2CppMethodInfo* method, void* obj, void** args, Il2CppObject** result = nullptr);

void* NewObject(Il2CppClass* klass);
void* NewArray(Il2CppClass* klass, uintptr_t length);
void* NewManagedString(const std::wstring& text);

uintptr_t Pin(void* obj);
void Unpin(uintptr_t& handle);

// Reference stores go through the GC write barrier when the game has one.
void SetRef(void* obj, int offset, void* value);
void SetArrayRef(void* array, uintptr_t index, void* value);

template <typename T>
inline T GetField(void* obj, int offset, T fallback = T{})
{
    return (obj && offset >= 0) ? *(T*)((unsigned char*)obj + offset) : fallback;
}

// Value fields only; references go through SetRef.
template <typename T>
inline void SetField(void* obj, int offset, T value)
{
    if (obj && offset >= 0)
        *(T*)((unsigned char*)obj + offset) = value;
}

inline uintptr_t ArrayLength(void* array)
{
    // Il2CppArray: klass, monitor, bounds, max_length, then the elements.
    return array ? *(uintptr_t*)((unsigned char*)array + 3 * sizeof(void*)) : 0;
}

inline void** ArrayData(void* array)
{
    return array ? (void**)((unsigned char*)array + 4 * sizeof(void*)) : nullptr;
}

// List<T>: element array and count, clamped to the array length.
int ListItems(void* list, void*** outData);

// System.String: length at 0x10, UTF-16 characters from 0x14.
bool ManagedChars(void* str, const wchar_t*& chars, int& length);
bool ManagedStringIs(void* str, const std::wstring& text, bool ignoreCase);
bool ManagedStringIs(void* str, const wchar_t* prefix, const std::wstring& text);
