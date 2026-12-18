# ReaderWTL

Pure Win32/WTL offline ebook reader. Static single-EXE build, no network, no third-party runtime DLLs.

## Features

- Formats: EPUB/OEB (streaming, random-access, lazy chapter loading), FB2, TXT, HTML/XHTML, RTF, TCR, PDB/PalmDoc/MOBI; PDF/CHM via system shell association.
- All original FBReader local settings preserved (registry-backed); network/online options removed.
- Native Windows look and feel (WTL + Common Controls v6 manifest), per-monitor DPI aware.
- GDI text layout + system GDI+ image decoding. Runs on Windows 7+.
- Target binary: single EXE, < 500 KB, static CRT (`/MT`).

## Build

Visual Studio 2022 (v143), Windows SDK 10.0.x:

```
msbuild ReaderWTL/ReaderWTL.vcxproj /p:Configuration=Release /p:Platform=x64
```

Output: `ReaderWTL/x64/Release/ReaderWTL.exe`

Dependencies are vendored in `ReaderWTL/3rdparty/` (zlib inflate subset + WTL 10.0 headers), so no vcpkg install is required. `ReaderWTL/vcpkg.json` also declares zlib for teams that prefer vcpkg.

See `ReaderWTL/BUILD.md` for details and `ReaderWTL/samples/*.cpp` for regression tests.

## CI

GitHub Actions (`.github/workflows/build.yml`) builds Release|x64 on `windows-latest`, verifies the PE header and the <500KB size target, and uploads the EXE as an artifact.
