<!-- Scope and installation notes for the Grabber Grab Fix module. -->
# Grabber Grab Fix

Fixes equipment hiding and player attachment during Mactera Grabber captures and releases in Deep Rock Galactic. Uses the original grab, object attachment, equipment and release routines. Version `0.1.1` supports Windows Steam builds `27284476` and `27111607` with UE4SS Lite.

## Install

1. Download the installable ZIP from the [latest GitHub release](https://github.com/LostPatrol/GrabberGrabFix/releases/latest) or build it from this checkout. Close the game and enable UE4SS in MintCat.
2. Choose **Add Mod → Local**, select the ZIP, enable it, and save. If you already installed the mod under its previous name, replace that entry.
3. Launch the game through MintCat.

With a manual UE4SS Lite installation, extract `main.dll` to `FSD/Binaries/Win64/ue4ss/mods/GrabberGrabFix/main.dll`. To uninstall, close the game and remove that DLL.

For multiplayer, the host runs the authoritative release and incoming fire protections. Install on each player's game to apply the local equipment and observer-position fixes there. The log beside the DLL reports `hooks_active` or the first failed binding.

## Build

Run `pwsh -File .\scripts\Build.ps1` with x64 MSVC and the Windows SDK. The script uses the neighboring Enemy Wave Indicator checkout for MinHook and the PE validation header. It checks the selected Steam executable and writes the installation ZIP to `dist`. Use `-GameExe` for a different Steam installation path.
