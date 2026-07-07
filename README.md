<div align="center">

<img src="assets/icon.png" alt="CustomStickerImporter Logo"  width="400" />

[![Version](https://img.shields.io/badge/version-1.0.0-blue.svg)](https://github.com/PCBSPartCreator/CustomStickerImporter/releases)
[![License](https://img.shields.io/badge/license-MIT-green.svg)](https://github.com/PCBSPartCreator/CustomStickerImporter/blob/main/LICENSE)
[![Platform](https://img.shields.io/badge/platform-Windows%20x64-lightgrey.svg)](https://github.com/PCBSPartCreator/CustomStickerImporter/blob/main)
[![Game](https://img.shields.io/badge/game-PC%20Building%20Simulator%202-orange.svg)](https://www.pcbuildingsim.com/)
[![Loader](https://img.shields.io/badge/loader-PCBS2.XPL-8A2BE2.svg)](https://github.com/PCBSPartCreator/PCBS2.XPL)
[![C++](https://img.shields.io/badge/C%2B%2B-14-00599C.svg?logo=cplusplus)](https://github.com/PCBSPartCreator/CustomStickerImporter/blob/main)

A [PCBS2.XPL](https://github.com/PCBSPartCreator/PCBS2.XPL) addon that adds your own PNG images as case stickers in PC Building Simulator 2.

Drop PNG files into a folder and they show up as a new **Custom** sticker category in the case-modding picker and in the in-game Screenshot editor. Right next to the built-in stickers. Subfolders become their own named categories, so you can organise large packs however you like. Stickers keep full colour and transparency, work when placed on a case, and survive save/reload.

[✨ Features](#-features) • [🔧 Requirements](#-requirements) • [📦 Installation](#-installation) • [🗂 Folder Structure](#-folder-structure) • [🖼 Image Format](#-image-format) • [🛠 Building from Source](#-building-from-source) • [🔬 How It Works](#-how-it-works)  
[📖 Usage Notes](#-usage-notes) • [🐛 Troubleshooting](#-troubleshooting) • [© Credits](#-credits)

</div>

## ✨ Features

✅ **Your PNGs as stickers**  
Any PNG in the addon folder becomes a usable case sticker, shown alongside the game's own stickers.

✅ **Automatic categories from folders**  
Root-level PNGs form the Custom category. Each subfolder with at least one PNG becomes its own category named after the folder.

✅ **Full colour + transparency**  
Stickers are decoded to true-colour RGBA and are not forced through the game's monochrome/branded tint.

✅ **Works everywhere stickers do**  
Picker thumbnails, placement on the case, save/reload restore, and the in-game Screenshot editor all show the correct custom image.

✅ **Stable across pack changes**  
A self-managed `StickerRegistry.txt` keeps every sticker's slot fixed, so adding or removing PNGs never swaps the image on an already-placed sticker.

✅ **No loader of its own**  
Runs as a native PCBS2.XPL addon and shares the loader's hook engine.

✅ **Drop-in**  
No config file to edit - the folder *is* the configuration.

✅ **Lightweight & self-contained**  
A single small DLL. PNG decoding uses the Windows Imaging Component already present on every Windows install.

✅ **Detailed logging**  
Per-file and per-category status written to `CustomStickerImporter.log` in the addon folder.

## 🔧 Requirements

- **Game**: [PC Building Simulator 2](https://store.epicgames.com/p/pc-building-simulator-2)
- **Loader**: [PCBS2.XPL](https://github.com/PCBSPartCreator/PCBS2.XPL) installed and working
- **OS**: Windows 10 / 11 (x64)
- **Runtime**: [Visual C++ Redistributable 2015-2026](https://visualstudio.microsoft.com/de/downloads/) (usually already installed)

## 📦 Installation

### Step 1: Install PCBS2.XPL

Custom Sticker Importer is a PCBS2.XPL addon, so the loader has to be installed first. Follow the [PCBS2.XPL installation steps](https://github.com/PCBSPartCreator/PCBS2.XPL#-installation).  
In short, place its `version.dll` next to `PCBS2.exe` and launch the game once so it creates the `addons/` folder.

### Step 2: Install the addon

1. Download the latest release.
2. Copy the DLL so it sits at:  
  
   ```
   ...\PCBuildingSimulator2\addons\CustomStickerImporter\CustomStickerImporter.dll
   ```
   The folder name matters - PCBS2.XPL scans `addons/` and the addon reads its PNGs from its own `addons/CustomStickerImporter/` folder.

### Step 3: Add your stickers

1. Put `.png` files into `addons\CustomStickerImporter\` (and/or into subfolders - see [Folder Structure](#-folder-structure)).
2. Launch the game, open **case customisation → stickers**, and pick the **Custom** category (plus any category named after your subfolders).

### Verification

The addon writes `CustomStickerImporter.log` inside `addons\CustomStickerImporter\`. A healthy run looks like this:

```
[CustomStickerImporter] Initializing...
[CustomStickerImporter] Sticker root folder: ...\addons\CustomStickerImporter
[CustomStickerImporter] Loaded PNG: ...\logo.png -> category 'Custom', sticker 'logo' size=512x512
[CustomStickerImporter] Total custom sticker categories loaded: 2, stickers: 7 (root: 4, folders: 3).
[CustomStickerImporter] Sticker index map saved: 7 entry(ies).
[CustomStickerImporter] IL2CPP / Unity bridge ready.
[CustomStickerImporter] Hooked CaseModUI.GetFilteredStickerGroups (via XPL).
[CustomStickerImporter] Initialized.
```

Then, the first time you open the sticker picker:

```
[CustomStickerImporter] EnsureStickersBuilt: building textures on first runtime sticker request.
[CustomStickerImporter] Texture build complete: 7 ready, 0 failed
[CustomStickerImporter] Managed custom sticker categories ready: 2 group(s), 7 sticker(s).
```

## 🗂 Folder Structure

Everything is driven by the layout of `addons\CustomStickerImporter\`. The folder is scanned **one level deep**:

```
addons\CustomStickerImporter\
  logo.png                <- becomes part of the "Custom" category
  smiley.png              <- becomes part of the "Custom" category
  Logos\                  <- a category named "Logos"
    amd.png
    intel.png
  Memes\                  <- a category named "Memes"
    doge.png
```

Rules:

- **PNGs directly in the root** join the **Custom** category.
- **Each immediate subfolder** that contains at least one PNG becomes a category named exactly after the folder.
- **Empty folders**, or a root with no PNGs, produce no category.
- Only **one level** of subfolders is scanned. PNGs nested deeper are ignored.
- **Picker order**: Custom first, then subfolder categories in alphabetical order.

The addon also keeps two of its own files in this folder - `CustomStickerImporter.log` and `StickerRegistry.txt` (see [Note 4](#note-4-stickerregistrytxt-and-stable-slots)). Leave `StickerRegistry.txt` in place; it is what keeps your placed stickers pointing at the right image.

## 🖼 Image Format

- **Format**: PNG only (`.png`). Other image types are ignored.
- **Name**: The file name without `.png` is the sticker's display name (e.g. `my logo.png` → "my logo"). Non-ASCII names are supported.
- **Colour**: Images are decoded to full RGBA. Transparency is preserved, and stickers are shown in full colour rather than tinted.
- **Size**: Any reasonable resolution up to 8192×8192. Square, power-of-two textures look best in the picker, but are not required.
- **Tip**: If a sticker ever appears as a white silhouette, re-export it as a standard 32-bit RGBA PNG - some exotic PNG encodings (indexed palettes, unusual transparency chunks) can decode oddly.

## 🛠 Building from Source

### Requirements

- **[Visual Studio](https://visualstudio.microsoft.com/de/downloads/)** with the *Desktop development with C++* workload
- **[Windows SDK 10](https://learn.microsoft.com/de-de/windows/apps/windows-sdk/downloads)**
- **C++ 14 or newer**

### Steps

1. Clone the repository.
2. Open the solution in Visual Studio.
3. Set the configuration to **Release / x64**.
4. Build. The output is `CustomStickerImporter.dll`.

No third-party libraries are vendored. PNG decoding uses the Windows Imaging Component (`windowscodecs.lib`, `ole32.lib`), which ship with Windows and are linked via `#pragma comment` in the source. Hooking is done entirely through PCBS2.XPL's exported `XPL_CreateHook`, resolved at runtime with `GetProcAddress` - so there is **no MinHook dependency and no import library** to add. The project targets x64 only, matching the game's 64-bit IL2CPP build.

### Project Layout

| File            | Purpose                                                                                          |
| --------------- | ------------------------------------------------------------------------------------------------ |
| `dllmain.cpp`   | The whole addon: XPL exports, PNG loading, IL2CPP bridge, texture building, and all game hooks    |
| `pch.h` / `framework.h` | Precompiled header pulling in `<windows.h>`                                                |

## 🔬 How It Works

PC Building Simulator 2 is a 64-bit Unity IL2CPP game. Custom Sticker Importer loads as a PCBS2.XPL addon and uses the loader's hook engine to feed the game its own textures wherever a sticker is requested. It never patches game files on disk and never constructs game data from scratch beyond the sticker objects it needs - it hands the game real Unity `Texture2D` objects built from your PNGs and lets the game's own UI and placement code do the rest.

1. **Load** - PCBS2.XPL calls `XPL_Initialize`. The addon scans `addons/CustomStickerImporter/`, reads every PNG (validating the header and size), and groups them into categories by folder.
2. **Assign stable slots** - Each sticker is matched against `StickerRegistry.txt` and given a permanent index, so previously placed stickers keep the exact image they had. New stickers take the next free slot; removed ones keep their slot reserved.
3. **Bridge & hook** - The addon resolves the IL2CPP runtime and the game's sticker classes, then installs its hooks through `XPL_CreateHook`. No MinHook of its own is initialised.
4. **Build lazily** - The first time the sticker picker actually asks for groups (on the main thread, with the GPU available), each PNG is decoded to RGBA via WIC and uploaded into a `Texture2D`; a `CaseStickerGroup` is built per category. Doing this on first use - not during early startup - avoids the blank-texture problem of building before the graphics device is ready.
5. **Serve** - Hooks on the sticker picker append the custom categories to the list, resolve names and thumbnails, force the correct texture when a sticker is placed on the case or restored from a save, and fill the Screenshot editor's separate sticker cache. To the game, the custom stickers behave like built-in ones.

### Technical Flow

```
┌──────────────────────────────────────────────────────────────┐
│ Load Phase  (XPL_Initialize)                                 │
├──────────────────────────────────────────────────────────────┤
│   Scan addons/CustomStickerImporter/ (root + subfolders)     │
│        │                                                     │
│        ▼                                                     │
│   Read PNG bytes, validate, group into categories            │
│        │                                                     │
│        ▼                                                     │
│   Assign stable indices from StickerRegistry.txt             │
│        │                                                     │
│        ▼                                                     │
│   Resolve IL2CPP classes, install hooks via XPL_CreateHook   │
└──────────────────────────────────────────────────────────────┘
                              │
                              ▼
┌──────────────────────────────────────────────────────────────┐
│ Build Phase  (first sticker-picker query, main thread)       │
├──────────────────────────────────────────────────────────────┤
│   Decode each PNG (WIC → RGBA32) → Texture2D (SetPixels32)   │
│        │                                                     │
│        ▼                                                     │
│   Build one CaseStickerGroup per category                    │
│        │                                                     │
│        ▼                                                     │
│   Inject groups into the manager, seed the texture cache     │
└──────────────────────────────────────────────────────────────┘
                              │
                              ▼
┌──────────────────────────────────────────────────────────────┐
│ Serve Phase  (while the modding UI / screenshot editor runs) │
├──────────────────────────────────────────────────────────────┤
│   • Append custom categories to the picker                   │
│   • Resolve custom names + thumbnails                        │
│   • Force custom texture on placement & save-restore         │
│   • Fill the Screenshot editor's sticker cache               │
└──────────────────────────────────────────────────────────────┘
```

## 📖 Usage Notes

### Note 1: Adding categories

To create a category, just make a subfolder inside `addons\CustomStickerImporter\` and put PNGs in it. The folder name is the category name shown in the picker. Loose PNGs in the root always belong to the **Custom** category.

### Note 2: Adding or removing stickers

Stickers are loaded fresh on every launch, so adding a sticker is just dropping a new PNG in; removing one is deleting the PNG. Thanks to stable slots (Note 4), doing so does not disturb stickers you have already placed on saved builds.

### Note 3: Naming

The display name is the file name without the extension. Rename the file to rename the sticker. Keeping file names stable is a good idea, since the name is part of a sticker's identity in `StickerRegistry.txt`.

### Note 4: StickerRegistry.txt and stable slots

Saved builds reference a sticker by a numeric slot, not by file name. `StickerRegistry.txt` (created automatically in the addon folder) maps each sticker - keyed by `category/filename` - to a permanent slot number:

- Known stickers keep their number.
- New stickers get the next free number.
- Deleted stickers keep their number reserved, so it is never reused.

This is what stops an already-placed sticker from silently changing image when you add or remove PNGs. Don't hand-edit the file; if you delete it, slots are re-assigned from scratch, which can shift the images on existing saved builds.

### Note 5: Screenshot editor

The in-game Screenshot editor has its own sticker system separate from the case-modding picker. Custom Sticker Importer supports it as well, so your stickers appear and place correctly there too.

### Note 6: Sharing sticker packs

To share a pack, zip your PNGs (keeping any subfolder structure) and have others extract them into their own `addons\CustomStickerImporter\` folder. Don't share `StickerRegistry.txt` - each install manages its own slots.

## 🐛 Troubleshooting

Most issues can be diagnosed from `CustomStickerImporter.log` in the addon folder. Check it first.

### The addon doesn't load

**Symptoms**: No `CustomStickerImporter.log` appears, or PCBS2.XPL's own log doesn't list the addon.

**Solutions**:

- Confirm the DLL is at `addons\CustomStickerImporter\CustomStickerImporter.dll` (exact folder name).
- Confirm PCBS2.XPL itself is installed and working - check its log lists `CustomStickerImporter` under loaded addons.
- If the log shows `XPL_CreateHook export not found; is PCBS2.XPL up to date?`, update PCBS2.XPL - this addon needs a loader version that exports the shared hook service.

### No custom stickers appear

**Symptoms**: The addon loads and logs stickers, but no **Custom** category shows in the picker.

**Solutions**:

- Check the log's `Total custom sticker categories loaded: ...` line. If it shows `0`, the folder had no valid PNGs - confirm the files are real `.png` images directly in `addons\CustomStickerImporter\` or a subfolder.
- Look for `Ignored invalid PNG:` or `Failed to read PNG:` lines pointing at a specific file.
- Make sure you're looking at the case **sticker** picker; the category is named **Custom** (plus any subfolder names).

### A sticker shows as a white shape

**Symptoms**: The sticker is there and selectable, but appears as a solid white silhouette.

**Solutions**:

- Re-export the image as a standard 32-bit RGBA PNG. Indexed-palette PNGs or ones with unusual transparency chunks can decode to white on this game build.

### A placed sticker changed image after I edited the folder

**Symptoms**: After adding or removing PNGs, a sticker on a saved build now shows a different image.

**Solutions**:

- This is what `StickerRegistry.txt` prevents - make sure it still exists in the addon folder and wasn't deleted. If it was deleted, slots get re-assigned and existing saves can shift. Restore it from a backup if you have one, otherwise re-place the affected stickers.

### "Class not found" in the log

**Symptoms**: Log lines like `CustomCaseManager class not found` or `CaseSticker class not found`.

**Solutions**:

- A game update likely changed the internal layout. Watch the repository for an updated release, or open an [issue](https://github.com/PCBSPartCreator/CustomStickerImporter/issues) with the log attached.
- Confirm you're running the official Epic Games build of the game.

## © Credits

- **[PCBS2.XPL](https://github.com/PCBSPartCreator/PCBS2.XPL)** - the mod loader that hosts this addon and provides the shared `XPL_CreateHook` hooking service
- **Windows Imaging Component** - built-in Windows PNG decoding (`windowscodecs`)

---

<div align="center">
  
**Made with ❤️ by anonymus637**  
<sub>Parts of this project and its documentation were created with the help of AI.</sub>
</div>
