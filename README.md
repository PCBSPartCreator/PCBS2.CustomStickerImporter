<div align="center">

<img src="assets/icon.png" alt="CustomStickerImporter Logo"  width="320" />

[![Version](https://img.shields.io/badge/version-1.0.1-blue.svg)](https://github.com/PCBSPartCreator/CustomStickerImporter/releases)
[![License](https://img.shields.io/badge/license-MIT-green.svg)](https://github.com/PCBSPartCreator/CustomStickerImporter/blob/main/LICENSE)
[![Platform](https://img.shields.io/badge/platform-Windows%20x64-lightgrey.svg)](https://github.com/PCBSPartCreator/CustomStickerImporter/blob/main)
[![Game](https://img.shields.io/badge/game-PC%20Building%20Simulator%202-orange.svg)](https://www.pcbuildingsim.com/)
[![Loader](https://img.shields.io/badge/loader-PCBS2.XPL%201.0.6%2B-8A2BE2.svg)](https://github.com/PCBSPartCreator/PCBS2.XPL)
[![C++](https://img.shields.io/badge/C%2B%2B-14-00599C.svg?logo=cplusplus)](https://github.com/PCBSPartCreator/CustomStickerImporter/blob/main)

A [PCBS2.XPL](https://github.com/PCBSPartCreator/PCBS2.XPL) addon that adds your own PNG images as case stickers in PC Building Simulator 2.

Drop PNG files into a folder and they show up as a new **Custom** sticker category in the case-modding picker and in the in-game Screenshot editor, right next to the built-in stickers. Subfolders become their own named categories, so you can organise large packs however you like. Stickers keep full colour and transparency, work when placed on a case, and survive save/reload.

[🆕 What's New](#-whats-new-in-101) • [✨ Features](#-features) • [🔧 Requirements](#-requirements) • [📦 Installation](#-installation) • [🗂 Folder Structure](#-folder-structure) • [🖼 Image Format](#-image-format) • [🛠 Building from Source](#-building-from-source) • [🔬 How It Works](#-how-it-works) •
[📖 Usage Notes](#-usage-notes) • [🐛 Troubleshooting](#-troubleshooting) • [© Credits](#-credits)

</div>

## 🆕 What's New in 1.0.1

**New**
- Folders and file names with umlauts and other special characters are handled correctly (full Unicode paths).
- No Visual C++ Redistributable needed anymore - the runtime is linked statically.
- The DLL's file properties now show version `1.0.1.0`, author and a short description.
- Folders that would clash with the game (stock sticker group names, the reserved root category name, linked folders) are skipped with a clear log message instead of causing trouble.

**Improved**
- Initialisation runs on a background thread and waits for `GameAssembly.dll`, so it no longer slows down game startup. PNGs are decoded in the background too.
- Hooks are disabled and removed and GC handles are released on shutdown, so the addon cleans up properly when the game closes.
- The log is much shorter: one line per step with a `[+]` / `[*]` / `[!]` / `[-]` tag, ending in a summary of how many stickers are ready and how many failed.
- The sticker folder is found from the DLL's own location instead of a hardcoded `addons\CustomStickerImporter` path.
- `StickerRegistry.txt` uses a simple `001 = name` format.
- If a hook or a game class is missing, only the affected part is turned off (for example the Screenshot editor or category titles), and an unexpected fault disables custom stickers for that session instead of taking the game down.

## ✨ Features

✅ **Your PNGs as stickers**  
Any PNG in the addon folder becomes a usable case sticker, shown alongside the game's own stickers.

✅ **Automatic categories from folders**  
Root-level PNGs form the Custom category. Each subfolder with at least one PNG becomes its own category named after the folder.

✅ **Any folder and file name**  
Umlauts, accents and other special characters work in folder names, file names and the game's install path.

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
A single small DLL with no Visual C++ Redistributable needed. PNG decoding uses the Windows Imaging Component already present on every Windows install.

✅ **Fast, quiet startup**  
Loads in the background without holding up the game, and cleans up after itself on exit.

✅ **Clear logging**  
`CustomStickerImporter.log` in the addon folder gives a short, tagged summary of what loaded, what was skipped and why.

## 🔧 Requirements

- **Game**: [PC Building Simulator 2](https://store.epicgames.com/p/pc-building-simulator-2) v1.18.x
- **Loader**: [PCBS2.XPL](https://github.com/PCBSPartCreator/PCBS2.XPL) v1.0.6 or newer, installed and working
- **OS**: Windows 10 / 11 (x64)

## 📦 Installation

### Step 1: Install PCBS2.XPL

Custom Sticker Importer is a PCBS2.XPL addon, so the loader has to be installed first. Follow the [PCBS2.XPL installation steps](https://github.com/PCBSPartCreator/PCBS2.XPL#-installation).  
In short, place its `version.dll` next to `PCBS2.exe` and launch the game once so it creates the `addons/` folder.

### Step 2: Install the addon

1. Download the latest release.
2. Extract it so the DLL sits at:  
  
   ```
   ...\PCBuildingSimulator2\addons\CustomStickerImporter\CustomStickerImporter.dll
   ```
   The addon reads its PNGs from the folder its DLL is in, wherever the game is installed.

### Step 3: Add your stickers

1. Put `.png` files into `addons\CustomStickerImporter\` (and/or into subfolders - see [Folder Structure](#-folder-structure)).
2. Launch the game, open **case customisation → stickers**, and pick the **Custom** category (plus any category named after your subfolders).

### Verification

The addon writes `CustomStickerImporter.log` inside `addons\CustomStickerImporter\`. A healthy run looks roughly like this (lines and numbers vary with your setup):

```
========================================
CustomStickerImporter v1.0.1
[+] PCBS2.XPL hook service found
[+] IL2CPP bridge ready
[+] Stickers: 7 in 2 categories (root: 4)
[*] Sticker registry saved: 7 entries
[+] Textures pre-built: 7/7
[+] Ready
```

| Tag   | Meaning                                                      |
| ----- | ------------------------------------------------------------ |
| `[+]` | Step succeeded                                               |
| `[*]` | Information                                                  |
| `[!]` | Something was skipped or a feature is limited - read the line |
| `[-]` | Error - custom stickers (or part of them) are disabled        |

## 🗂 Folder Structure

Everything is driven by the layout of `addons\CustomStickerImporter\`. The folder is scanned **one level deep**:

```
addons\CustomStickerImporter\
  logo.png                <- becomes part of the "Custom" category
  smiley.png              <- becomes part of the "Custom" category
  Logos\                  <- a category named "Logos"
    amd.png
    intel.png
  Café Racer\             <- a category named "Café Racer"
    rücklicht.png
```

Rules:

- **PNGs directly in the root** join the **Custom** category.
- **Each immediate subfolder** that contains at least one PNG becomes a category named exactly after the folder. Special characters are fine.
- **Empty folders**, or a root with no PNGs, produce no category.
- Only **one level** of subfolders is scanned. Deeper folders are ignored and noted in the log.
- **Skipped folders** (with a `[!]` line in the log):
  - a subfolder that uses the name reserved for root-level stickers (the **Custom** category),
  - a subfolder named like one of the game's own sticker groups - rename it,
  - linked folders (symlinks / junctions).
- **Picker order**: Custom first, then subfolder categories in alphabetical order.

The addon also keeps two of its own files in this folder - `CustomStickerImporter.log` and `StickerRegistry.txt` (see [Note 4](#note-4-stickerregistrytxt-and-stable-slots)). Leave `StickerRegistry.txt` in place; it is what keeps your placed stickers pointing at the right image.

## 🖼 Image Format

- **Format**: PNG only (`.png`). Other image types are ignored; broken PNGs are skipped and listed in the log.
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

The Release build links the C++ runtime statically (`/MT`), which is why users don't need the Visual C++ Redistributable. Keep it that way if you change the project settings.

No third-party libraries are vendored. PNG decoding uses the Windows Imaging Component (`windowscodecs.lib`, `ole32.lib`), which ship with Windows and are linked via `#pragma comment` in the source. Hooking is done entirely through PCBS2.XPL's exported `XPL_CreateHook`, `XPL_DisableHook` and `XPL_RemoveHook`, resolved at runtime with `GetProcAddress` - so there is **no MinHook dependency and no import library** to add. The project targets x64 only, matching the game's 64-bit IL2CPP build.

### Project Layout

| File            | Purpose                                                                                          |
| --------------- | ------------------------------------------------------------------------------------------------ |
| `dllmain.cpp`   | The whole addon: XPL exports, PNG loading, IL2CPP bridge, texture building, and all game hooks    |
| `pch.h` / `framework.h` | Precompiled header pulling in `<windows.h>`                                                |

## 🔬 How It Works

PC Building Simulator 2 is a 64-bit Unity IL2CPP game. Custom Sticker Importer loads as a PCBS2.XPL addon and uses the loader's hook engine to feed the game its own textures wherever a sticker is requested. It never patches game files on disk - it hands the game real Unity `Texture2D` objects built from your PNGs and lets the game's own UI and placement code do the rest.

1. **Start in the background** - PCBS2.XPL calls `XPL_Initialize`, which only starts a worker thread and returns, so game startup isn't held up. The worker finds the addon folder from the DLL's own path and waits until `GameAssembly.dll` is loaded.
2. **Scan & decode** - The folder is scanned with Unicode paths (root + one level of subfolders). Each PNG is validated and grouped into a category; decoding to RGBA happens on a background thread. If that thread can't start, PNGs are decoded on first use instead.
3. **Assign stable slots** - Each sticker is matched against `StickerRegistry.txt` (`001 = name` lines) and given a permanent number, so previously placed stickers keep the exact image they had.
4. **Bridge & hook** - The addon resolves the IL2CPP runtime and the game's sticker classes, then installs its hooks through `XPL_CreateHook`. If an optional hook is missing, only that part (UI text, Screenshot editor, …) is turned off.
5. **Build textures** - Once the game is ready, each decoded image is uploaded into a `Texture2D` and one `CaseStickerGroup` is built per category. Building is retried if the game isn't ready yet.
6. **Serve** - Hooks on the sticker picker append the custom categories, resolve names and thumbnails, force the correct texture when a sticker is placed or restored from a save, and fill the Screenshot editor's separate sticker cache. To the game, the custom stickers behave like built-in ones.
7. **Shut down** - On `XPL_Shutdown` the hooks are disabled and removed through PCBS2.XPL and all GC handles are freed.

### Technical Flow

```
┌──────────────────────────────────────────────────────────────┐
│ Load Phase  (XPL_Initialize → background thread)             │
├──────────────────────────────────────────────────────────────┤
│   Locate addon folder from the DLL path                      │
│        │                                                     │
│        ▼                                                     │
│   Wait for GameAssembly.dll                                  │
│        │                                                     │
│        ▼                                                     │
│   Scan folder (Unicode), validate PNGs, build categories     │
│   Decode PNGs to RGBA on a decode thread                     │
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
│ Build Phase  (once the game is ready, retried if needed)     │
├──────────────────────────────────────────────────────────────┤
│   Upload decoded images → Texture2D                          │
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
                              │
                              ▼
┌──────────────────────────────────────────────────────────────┐
│ Shutdown  (XPL_Shutdown)                                     │
├──────────────────────────────────────────────────────────────┤
│   Disable + remove hooks via PCBS2.XPL, free GC handles      │
└──────────────────────────────────────────────────────────────┘
```

### Hooked Methods

| Area              | Methods                                                                                                        |
| ----------------- | -------------------------------------------------------------------------------------------------------------- |
| Sticker picker    | `GetFilteredStickerGroups`, `UpdateStickerScroller`, `SetStickerGroup`, `AddStickerToUI`, `AddStickerToHierarcy` |
| Names & textures  | `IndexedSticker.GrabTexture`, `IndexedSticker.get_name`, `IndexedSticker.get_isBranded`, `GetLocalisedString`, `GetTextureByType`, `GetTextureName` |
| Placed stickers   | `GetStickerFromPrim`, `HasLoadedSticker`                                                                       |
| Screenshot editor | `ScreenshotMenu.LoadStickers`, `ScreenshotMenu.LoadBufferedItems`                                              |

## 📖 Usage Notes

### Note 1: Adding categories

To create a category, just make a subfolder inside `addons\CustomStickerImporter\` and put PNGs in it. The folder name is the category name shown in the picker. Loose PNGs in the root always belong to the **Custom** category. Don't name a folder like one of the game's own sticker groups - it will be skipped.

### Note 2: Adding or removing stickers

Stickers are loaded fresh on every launch, so adding a sticker is just dropping a new PNG in; removing one is deleting the PNG. Thanks to stable slots (Note 4), doing so does not disturb stickers you have already placed on saved builds.

### Note 3: Naming

The display name is the file name without the extension. Rename the file to rename the sticker. Keeping file names stable is a good idea, since the name is part of a sticker's identity in `StickerRegistry.txt`.

### Note 4: StickerRegistry.txt and stable slots

Saved builds reference a sticker by a numeric slot, not by file name. `StickerRegistry.txt` (created automatically in the addon folder) maps each sticker to a permanent slot number, one `001 = name` line per sticker:

- Known stickers keep their number.
- New stickers get the next free number.
- Deleted stickers keep their number reserved, so it is never reused.

This is what stops an already-placed sticker from silently changing image when you add or remove PNGs. Don't hand-edit the file; if you delete it, slots are re-assigned from scratch, which can shift the images on existing saved builds.

### Note 5: Screenshot editor

The in-game Screenshot editor has its own sticker system separate from the case-modding picker. Custom Sticker Importer supports it as well, so your stickers appear and place correctly there too.

### Note 6: Sharing sticker packs

To share a pack, zip your PNGs (keeping any subfolder structure) and have others extract them into their own `addons\CustomStickerImporter\` folder. Don't share `StickerRegistry.txt` - each install manages its own slots.

### Note 7: Removing the addon

Delete the `addons\CustomStickerImporter\` folder. Custom stickers only exist while the addon is loaded, so any custom sticker on a saved build disappears from that build.

## 🐛 Troubleshooting

Most issues can be diagnosed from `CustomStickerImporter.log` in the addon folder. Check it first - every `[!]` and `[-]` line says what was skipped or disabled.

### The addon doesn't load

**Symptoms**: No `CustomStickerImporter.log` appears, or PCBS2.XPL's own log doesn't list the addon.

**Solutions**:

- Confirm the DLL is inside its own folder under `addons\`, e.g. `addons\CustomStickerImporter\CustomStickerImporter.dll`.
- Confirm PCBS2.XPL itself is installed and working - check its log lists `CustomStickerImporter` under loaded addons.
- If the log shows `[-] PCBS2.XPL hook service not found.` or `[!] PCBS2.XPL hook service found (pre-1.0.6, no disable/remove)`, update PCBS2.XPL to v1.0.6 or newer.
- If the log shows `[-] GameAssembly.dll not found.`, the addon is running in the wrong process or the game install is incomplete.

### No custom stickers appear

**Symptoms**: The addon loads, but no **Custom** category shows in the picker.

**Solutions**:

- Check the `[+] Stickers: … in … categories` line. If it says `0`, or you see `[*] No stickers found; hooks not installed`, the folder had no valid PNGs - confirm the files are real `.png` images directly in the addon folder or a subfolder.
- Look for `[!] Ignored invalid PNG:` or `[!] Failed to read PNG:` lines pointing at a specific file.
- Look for `[!] Category '…' uses the name of a stock sticker group and was skipped` or `[!] PNGs in folder '…' skipped` - rename that folder.
- Make sure you're looking at the case **sticker** picker; the category is named **Custom** (plus any subfolder names).

### Stickers missing only in the Screenshot editor, or category titles are empty

**Symptoms**: Stickers work on the case, but not in the Screenshot editor, or a category tab shows no title.

**Solutions**:

- Look for `[!] Screenshot menu hooks incomplete` or `[!] UI text hooks incomplete`. A game update probably changed those methods - open an [issue](https://github.com/PCBSPartCreator/CustomStickerImporter/issues) with the log attached.

### A sticker shows as a white shape

**Symptoms**: The sticker is there and selectable, but appears as a solid white silhouette.

**Solutions**:

- Re-export the image as a standard 32-bit RGBA PNG. Indexed-palette PNGs or ones with unusual transparency chunks can decode to white on this game build.

### A placed sticker changed image after I edited the folder

**Symptoms**: After adding or removing PNGs, a sticker on a saved build now shows a different image.

**Solutions**:

- This is what `StickerRegistry.txt` prevents - make sure it still exists in the addon folder and wasn't deleted. If it was deleted, slots get re-assigned and existing saves can shift. Restore it from a backup if you have one, otherwise re-place the affected stickers.
- If the log shows `[!] Could not write StickerRegistry.txt`, check that the addon folder isn't read-only.

### "Class not found" or "custom stickers disabled" in the log

**Symptoms**: Lines like `[-] Class not found: …`, `[-] Core hook missing; custom stickers disabled.` or `[-] Fault in …; custom stickers disabled for this session.`

**Solutions**:

- A game update likely changed the internal layout. The game keeps running, but custom stickers are off for that session. Watch the repository for an updated release, or open an [issue](https://github.com/PCBSPartCreator/CustomStickerImporter/issues) with the log attached.
- Confirm you're running the official Epic Games build of the game.

## © Credits

- **[PCBS2.XPL](https://github.com/PCBSPartCreator/PCBS2.XPL)** - the mod loader that hosts this addon and provides the shared hooking service
- **Windows Imaging Component** - built-in Windows PNG decoding (`windowscodecs`)

---

<div align="center">
  
**Made with ❤️ by anonymus637**  
<sub>Parts of this project and its documentation were created with the help of AI.</sub>
</div>
