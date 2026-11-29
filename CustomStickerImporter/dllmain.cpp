// CustomStickerImporter for PC Building Simulator 2, loaded by PCBS2.XPL.
//
// Loads PNG stickers from the addon folder into the case-modding sticker
// picker and the screenshot menu. Root-level PNGs form the "Custom" category;
// every subfolder with PNGs becomes its own category.
//
// dllmain.cpp   XPL exports and lifecycle
// stickers.cpp  folder scan and StickerRegistry.txt
// textures.cpp  PNG decoding, Texture2D/Sprite creation
// groups.cpp    CaseStickerGroups and their injection into the game
// hooks.cpp     detours and hook installation
// il2cpp.cpp    IL2CPP API and game type resolution
// util.cpp      log, text and file helpers

#include "csi.h"
#include "xpl_api.h"
#include "version.h"

HMODULE g_module = nullptr;
std::wstring g_addonDir;

// RTTI is off and type_info::name() is never called, so the CRT's cleanup has
// nothing to free; its own version would pull in the C++ name undecorator.
extern "C" void __cdecl __std_type_info_destroy_list(void*) {}

XPL_EXPORT
const char* XPL_GetName()
{
    return "CustomStickerImporter";
}

XPL_EXPORT
const char* XPL_GetVersion()
{
    return CSI_VERSION_STR;
}

XPL_EXPORT
bool XPL_Initialize(const char* gameDir)
{
    // Stickers, registry and log live next to the DLL, wherever XPL found it.
    g_addonDir = GetModuleDirectory();

    if (!gameDir || !gameDir[0] || g_addonDir.empty())
        return false;

    OpenLog();
    Logf("========================================");
    Logf("CustomStickerImporter v" CSI_VERSION_STR);
    Logf("========================================");

    LoadStickerFiles();
    AssignStableIndices();

    if (g_stickers.empty())
    {
        Logf("[*] No stickers found; hooks not installed");
        return true;
    }

    if (!InitIl2Cpp())
    {
        CloseLog();
        return false;
    }

    if (!InstallHooks())
    {
        // XPL 1.0.6 removes our hooks and unloads us on false. Older versions
        // cannot remove hooks, so stay loaded and keep them inert instead.
        if (HookServiceFound() && !CanRemoveHooks())
            return true;

        CloseLog();
        return false;
    }

    // Started last: on a false return XPL unloads the DLL, and a running
    // thread inside it would crash.
    StartDecoding();

    g_hooksInstalled = true;
    g_active = true;
    Logf("[+] Ready");
    return true;
}

XPL_EXPORT
void XPL_Tick()
{
    if (g_active)
        PrebuildTick();
}

XPL_EXPORT
void XPL_Shutdown()
{
    // Stop every detour before Unity tears the scene down.
    g_active = false;
    g_hooksInstalled = false;
    DisableAllHooks();

    Logf("[*] Shutdown");
    CloseLog();
}

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID)
{
    // No DisableThreadLibraryCalls: the static CRT needs the thread notifications,
    // and the decoder thread uses CRT and STL.
    if (reason == DLL_PROCESS_ATTACH)
        g_module = module;

    return TRUE;
}
