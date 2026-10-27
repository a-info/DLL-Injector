# DLL Injector

A native Windows GUI tool for injecting DLLs into running processes, built with Dear ImGui, DirectX 11 and FreeType. It combines a conventional remote-thread injector with a handle-hijacking path for targets that are difficult to open directly.

- **Version:** 0.1.0
- **Platform:** Windows x64
- **UI:** Dear ImGui over a DirectX 11 swap chain, per-monitor DPI aware
- **License:** MIT

## Features

- **Dual injection engine**
  - *Standard path* — `OpenProcess` → `VirtualAllocEx` → `WriteProcessMemory` → `CreateRemoteThread(kernel32!LoadLibraryW)` → `GetExitCodeThread` → `VirtualFreeEx`.
  - *Handle-hijack path* — enumerates the system handle table via `NtQuerySystemInformation(SystemExtendedHandleInformation)`, locates a process that already holds a `PROCESS_VM_OPERATION` handle to the target, duplicates it with `DuplicateHandle`, validates it, and injects through the borrowed handle. Useful when a direct `OpenProcess` is blocked or restricted.
- **Target-aware routing** — protected/known targets are dispatched to the hijack-only path, everything else uses standard injection.
- **Live process list** — enumerates running processes with PID, name, image path and bitness (WoW64 detection included).
- **Modern interface** — custom glass-styled rendering, FontAwesome 6 icon glyphs and FreeType-hinted font atlas.
- **Runs elevated** — the executable requests `requireAdministrator` via its embedded application manifest, so it can open and inject into protected processes.
- **Diagnostics** — per-injection result reporting (loaded modules, remote handle, hijack status, error text).

## Requirements

- Windows 10/11 x64
- Visual Studio 2022 (MSVC toolset) with the Windows 10/11 SDK
- DirectX 11 (in-box on modern Windows)

All third-party dependencies are vendored under [`thirdparty/`](thirdparty/) — no package restore is required.

## Building

Open [`DLL_Injector.sln`](DLL_Injector.sln) in Visual Studio and build the **Release x64** configuration, or use MSBuild from a developer command prompt:

```powershell
msbuild DLL_Injector.sln /t:Rebuild /p:Configuration=Release /p:Platform=x64 /m
```

The output binary is written to `Release\DLL Injector.exe`.

> The build is configured with strict warnings-as-errors (`/W4 /WX`). Close any running instance of the injector before rebuilding to avoid a link lock (`LNK1168`) on the output executable.

### Optional: protected release build

[`Build Protected EXE.bat`](Build Protected EXE.bat) rebuilds the project, packs the executable with VMProtect and applies an Authenticode signature to the packed output. Adjust the VMProtect path and certificate thumbprint at the top of the script before use.

## Usage

1. Launch `DLL Injector.exe` (the UAC prompt will request elevation).
2. Select a target process from the live process list.
3. Choose one or more DLL files to inject.
4. Trigger injection and review the result notification for the PID, loaded module count and injection method.

## Project Layout

```
src/
  core/        application config, environment access, diagnostics
  features/    injection engine (standard + handle-hijack) and its UI view
  platform/    Win32 window + DirectX 11 renderer
  ui/          styling, widgets, text, shapes, cursor
  Fonts/       FreeType font atlas and FontAwesome 6 glyph data
  assets/      asset loading
  resources/   application manifest, icon, RC script
thirdparty/
  imgui/       Dear ImGui + Win32/DX11 backends
  freetype/    FreeType headers and prebuilt win64 library
  stb/         stb_image
```

## Configuration

Runtime configuration is read from environment variables under the `DLL_INJECTOR_` prefix.

## License

Distributed under the MIT License. See [`LICENSE`](LICENSE) for details.
