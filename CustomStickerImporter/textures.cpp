#include "csi.h"
#include <wincodec.h>

#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "ole32.lib")

// =====================================================
// PNG decoding (worker thread)
// =====================================================
// Decoding is CPU-only, so it runs on a worker started at the end of
// XPL_Initialize. The worker touches nothing but each sticker's
// bytes/rgba/width/height; Unity objects are created on the main thread.

static HANDLE g_decodeThread = nullptr;
static volatile LONG g_decodeDone = 0;
static ULONGLONG g_decodeStart = 0;
static size_t g_prebuildNext = 0;

template <typename T>
static void SafeRelease(T*& value)
{
    if (value)
        value->Release();

    value = nullptr;
}

static bool DecodePng(IWICImagingFactory* factory, const std::vector<unsigned char>& bytes,
    std::vector<unsigned char>& rgba, int& width, int& height)
{
    rgba.clear();

    if (!factory || bytes.empty())
        return false;

    IWICStream* stream = nullptr;
    IWICBitmapDecoder* decoder = nullptr;
    IWICBitmapFrameDecode* frame = nullptr;
    IWICFormatConverter* converter = nullptr;
    UINT w = 0;
    UINT h = 0;

    HRESULT hr = factory->CreateStream(&stream);

    if (SUCCEEDED(hr))
        hr = stream->InitializeFromMemory((BYTE*)bytes.data(), (DWORD)bytes.size());

    if (SUCCEEDED(hr))
        hr = factory->CreateDecoderFromStream(stream, nullptr, WICDecodeMetadataCacheOnLoad, &decoder);

    if (SUCCEEDED(hr))
        hr = decoder->GetFrame(0, &frame);

    if (SUCCEEDED(hr))
        hr = frame->GetSize(&w, &h);

    if (SUCCEEDED(hr) && (w == 0 || h == 0 || w > 8192 || h > 8192))
        hr = E_FAIL;

    if (SUCCEEDED(hr))
        hr = factory->CreateFormatConverter(&converter);

    // Indexed and tRNS PNGs come out white on this Unity build unless
    // everything is converted to plain 32-bit RGBA first.
    if (SUCCEEDED(hr))
        hr = converter->Initialize(frame, GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone,
            nullptr, 0.0, WICBitmapPaletteTypeCustom);

    if (SUCCEEDED(hr))
    {
        rgba.resize((size_t)w * h * 4);
        hr = converter->CopyPixels(nullptr, w * 4, (UINT)rgba.size(), rgba.data());
    }

    SafeRelease(converter);
    SafeRelease(frame);
    SafeRelease(decoder);
    SafeRelease(stream);

    if (FAILED(hr))
    {
        std::vector<unsigned char>().swap(rgba);
        return false;
    }

    width = (int)w;
    height = (int)h;
    return true;
}

static DWORD WINAPI DecodeStickers(LPVOID)
{
    HRESULT coHr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    IWICImagingFactory* factory = nullptr;

    // RPC_E_CHANGED_MODE only happens on the synchronous fallback (main thread, STA).
    if (SUCCEEDED(coHr) || coHr == RPC_E_CHANGED_MODE)
        CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory));

    for (CustomSticker& sticker : g_stickers)
    {
        DecodePng(factory, sticker.bytes, sticker.rgba, sticker.width, sticker.height);
        std::vector<unsigned char>().swap(sticker.bytes);
    }

    SafeRelease(factory);

    if (SUCCEEDED(coHr))
        CoUninitialize();

    InterlockedExchange(&g_decodeDone, 1);
    return 0;
}

void StartDecoding()
{
    g_decodeStart = GetTickCount64();
    g_decodeThread = CreateThread(nullptr, 0, DecodeStickers, nullptr, 0, nullptr);

    if (!g_decodeThread)
        Logf("[!] Decode thread could not be started; PNGs are decoded on first use.");
}

void FinishDecoding()
{
    if (g_decodeThread)
    {
        WaitForSingleObject(g_decodeThread, INFINITE);
        CloseHandle(g_decodeThread);
        g_decodeThread = nullptr;
    }
    else if (!g_decodeDone)
    {
        DecodeStickers(nullptr);
    }
}

// =====================================================
// Unity objects
// =====================================================

// Keeps script-created assets out of UnloadUnusedAssets, which runs on save
// load and would otherwise free the GPU texture and leave a white shell.
static void MarkDontUnload(void* obj)
{
    if (!obj || !g_game.setHideFlags)
        return;

    int flags = 61; // HideFlags.HideAndDontSave, includes DontUnloadUnusedAsset
    void* args[1] = { &flags };
    Invoke(g_game.setHideFlags, obj, args);
}

struct TextureMethods
{
    bool resolved = false;
    const Il2CppMethodInfo* ctor = nullptr;
    const Il2CppMethodInfo* setPixels32 = nullptr;
    const Il2CppMethodInfo* apply2 = nullptr;
    const Il2CppMethodInfo* apply0 = nullptr;
};

static const TextureMethods& GetTextureMethods()
{
    static TextureMethods m;

    if (m.resolved)
        return m;

    m.resolved = true;
    Il2CppClass* klass = g_game.texture2D;

    // Texture2D has several 4- and 5-argument constructors, so the typed
    // lookups come first; the argument-count ones are only a fallback.
    static const char* const ctor5[] = { "System.Int32", "System.Int32", "UnityEngine.TextureFormat", "System.Boolean", "System.Boolean" };
    static const char* const ctor4[] = { "System.Int32", "System.Int32", "UnityEngine.TextureFormat", "System.Boolean" };
    static const char* const color32[] = { "UnityEngine.Color32" };
    static const char* const apply[] = { "System.Boolean", "System.Boolean" };

    m.ctor = FindMethodByTypes(klass, ".ctor", ctor5, 5);
    if (!m.ctor)
        m.ctor = FindMethodByTypes(klass, ".ctor", ctor4, 4);
    if (!m.ctor)
        m.ctor = il2cpp.class_get_method_from_name(klass, ".ctor", 5);
    if (!m.ctor)
        m.ctor = il2cpp.class_get_method_from_name(klass, ".ctor", 4);

    m.setPixels32 = FindMethodByTypes(klass, "SetPixels32", color32, 1);
    if (!m.setPixels32)
        m.setPixels32 = il2cpp.class_get_method_from_name(klass, "SetPixels32", 1);

    m.apply2 = FindMethodByTypes(klass, "Apply", apply, 2);
    if (!m.apply2)
        m.apply2 = il2cpp.class_get_method_from_name(klass, "Apply", 2);

    m.apply0 = il2cpp.class_get_method_from_name(klass, "Apply", 0);

    if (!m.ctor || !m.setPixels32 || (!m.apply2 && !m.apply0))
        Logf("[-] Texture2D constructor/SetPixels32/Apply not found; no textures can be created.");

    return m;
}

// Color32[] from top-down RGBA; SetPixels32 wants the bottom row first.
static void* CreateColor32Array(const std::vector<unsigned char>& rgba, int width, int height)
{
    size_t rowBytes = (size_t)width * 4;
    void* array = NewArray(g_game.color32, (uintptr_t)width * height);
    unsigned char* dst = (unsigned char*)ArrayData(array);

    if (!dst || rgba.size() != rowBytes * height)
        return nullptr;

    for (int y = 0; y < height; ++y)
        memcpy(dst + (size_t)y * rowBytes, rgba.data() + (size_t)(height - 1 - y) * rowBytes, rowBytes);

    return array;
}

// LoadImage is broken on this build and a raw upload goes white, so pixels
// decoded by WIC are uploaded with SetPixels32.
static void* CreateTexture(const CustomSticker& sticker)
{
    const TextureMethods& m = GetTextureMethods();

    if (!m.ctor || !m.setPixels32 || (!m.apply2 && !m.apply0))
        return nullptr;

    void* texture = il2cpp.object_new(g_game.texture2D);
    if (!texture)
        return nullptr;

    int width = sticker.width;
    int height = sticker.height;
    int format = 4;         // TextureFormat.RGBA32
    bool mipChain = true;   // mipmaps keep previews and distant stickers from shimmering
    bool linear = false;
    // The 4-argument constructor simply ignores the last entry.
    void* ctorArgs[5] = { &width, &height, &format, &mipChain, &linear };

    if (!Invoke(m.ctor, texture, ctorArgs))
        return nullptr;

    void* pixels = CreateColor32Array(sticker.rgba, width, height);
    void* setArgs[1] = { pixels };

    if (!pixels || !Invoke(m.setPixels32, texture, setArgs))
        return nullptr;

    // The CPU copy is dropped; nothing reads sticker pixels back.
    bool updateMipmaps = true;
    bool noLongerReadable = true;
    void* applyArgs[2] = { &updateMipmaps, &noLongerReadable };

    if (!(m.apply2 ? Invoke(m.apply2, texture, applyArgs) : Invoke(m.apply0, texture, nullptr)))
        return nullptr;

    MarkDontUnload(texture);
    return texture;
}

void* CreateSpriteFromTexture(void* texture, int width, int height)
{
    if (!texture || !g_game.spriteCreate || width <= 0 || height <= 0)
        return nullptr;

    float rect[4] = { 0.0f, 0.0f, (float)width, (float)height };   // Rect x, y, w, h
    float pivot[2] = { 0.5f, 0.5f };                               // Vector2
    void* args[3] = { texture, rect, pivot };
    Il2CppObject* sprite = nullptr;

    if (!Invoke(g_game.spriteCreate, nullptr, args, &sprite) || !sprite)
    {
        Logf("[!] Sprite.Create failed.");
        return nullptr;
    }

    MarkDontUnload(sprite);
    return sprite;
}

// Keeps the pixels if the upload fails, so a later attempt can retry.
bool BuildStickerTexture(CustomSticker& sticker)
{
    if (sticker.texture)
        return true;

    if (sticker.rgba.empty())
    {
        Logf("[!] PNG could not be decoded: %s", ToUtf8(sticker.stableId).c_str());
        return false;
    }

    void* texture = CreateTexture(sticker);
    uintptr_t handle = Pin(texture);

    if (!handle)
    {
        Logf("[!] Texture2D creation failed: %s", ToUtf8(sticker.stableId).c_str());
        return false;
    }

    sticker.texture = texture;
    sticker.textureHandle = handle;
    std::vector<unsigned char>().swap(sticker.rgba);
    return true;
}

void BuildStickerTextures()
{
    int ready = 0;

    for (CustomSticker& sticker : g_stickers)
    {
        if (BuildStickerTexture(sticker))
            ready++;
    }

    int failed = (int)g_stickers.size() - ready;
    Logf("%s Textures: %d ready, %d failed", failed ? "[!]" : "[+]", ready, failed);
}

// Uploads one texture per frame once the game runs, so opening the picker for
// the first time has nothing left to upload. The groups are still built on
// first use: the stock-name check needs a CustomCaseManager.
void PrebuildTick()
{
    if (g_groupsBuilt || g_prebuildNext >= g_stickers.size())
        return;

    // XPL calls the tick on every invoke during the startup frame, before the
    // GPU is ready; textures made then come out white.
    if (!g_decodeDone || GetTickCount64() - g_decodeStart < 5000)
        return;

    Guarded("Tick", []
    {
        FinishDecoding();

        while (g_prebuildNext < g_stickers.size())
        {
            CustomSticker& sticker = g_stickers[g_prebuildNext++];

            if (!sticker.texture && !sticker.rgba.empty())
            {
                BuildStickerTexture(sticker);
                break;
            }
        }

        if (g_prebuildNext < g_stickers.size())
            return;

        unsigned ready = 0;
        for (const CustomSticker& sticker : g_stickers)
            ready += sticker.texture ? 1 : 0;

        Logf("[+] Textures pre-built: %u/%u", ready, (unsigned)g_stickers.size());
    });
}
