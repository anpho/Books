#!/usr/bin/env bash
# CI 构建脚本：由 GitHub Actions 的 msvc-dev-cmd 提供 cl/link/rc 与 INCLUDE/LIB 环境。
# 直接用 cl.exe 编译（已验证路径），避免 msbuild 的项目配置差异。
set -euo pipefail
export MSYS2_ARG_CONV_EXCL="*"

# 用 pwd -W 取 Windows 风格路径(D:/a/...)，避免 MSYS 把 /d/a/... 当作选项传给 cl.exe
PROJ="$(cd "$(dirname "$0")" && pwd -W 2>/dev/null || pwd)"
OBJ="$PROJ/build/obj"
mkdir -p "$OBJ"

# msvc-dev-cmd 已设置 INCLUDE/LIB/VCToolsInstallDir/WindowsSdkDir 等环境。
# 关键：Git Bash 里 `link` 会先命中 coreutils 的 link，必须用 MSVC 的绝对路径。
VCT="${VCToolsInstallDir:-${VCINSTALLDIR}Tools/MSVC/14.52.37025/}"
VCT="${VCT%/}"
LINK_EXE="$VCT/bin/Hostx64/x64/link.exe"
CL_EXE="$VCT/bin/Hostx64/x64/cl.exe"
SDK="${WindowsSdkDir%/}"
SDKV="${WindowsSDKVersion%\\}"
RC_EXE="$SDK/bin/$SDKV/x64/rc.exe"
[ -x "$LINK_EXE" ] || LINK_EXE="link.exe"
[ -x "$CL_EXE" ] || CL_EXE="cl"
[ -x "$RC_EXE" ] || RC_EXE="rc"

CFLAGS=(/nologo /c /MT /O1 /std:c++17 /utf-8 /EHsc /W3 /GS- /Gy /GF
  /DWIN32 /D_WINDOWS /DNDEBUG /D_UNICODE /DUNICODE
  /D_WIN32_WINNT=0x0601 /DWINVER=0x0601 /D_ATL_CSTRING_EXPLICIT_CONSTRUCTORS
  "/I$PROJ/src" "/I$PROJ/src/res" "/I$PROJ/3rdparty/zlib" "/I$PROJ/3rdparty/wtl/Include")

CPPS=(
  "src/App.cpp" "src/core/Xml.cpp" "src/core/Settings.cpp" "src/core/Encoding.cpp"
  "src/archive/Archive.cpp" "src/formats/FormatRegistry.cpp" "src/formats/Epub.cpp"
  "src/formats/HtmlToModel.cpp" "src/formats/Txt.cpp" "src/formats/Fb2.cpp"
  "src/formats/Html.cpp" "src/formats/Rtf.cpp" "src/formats/Tcr.cpp"
  "src/formats/Pdb.cpp" "src/formats/SystemFmt.cpp"
)
CS=("3rdparty/zlib/adler32.c" "3rdparty/zlib/crc32.c" "3rdparty/zlib/inffast.c"
    "3rdparty/zlib/inflate.c" "3rdparty/zlib/inftrees.c" "3rdparty/zlib/zutil.c")

OBJS=()
for f in "${CPPS[@]}"; do
  name=$(echo "$f" | tr '/' '_' | sed 's/\.cpp$/.obj/')
  echo "== CC $f =="
  "$CL_EXE" "${CFLAGS[@]}" "/Fo$OBJ/$name" "$PROJ/$f"
  OBJS+=("$OBJ/$name")
done
for f in "${CS[@]}"; do
  name=$(echo "$f" | tr '/' '_' | sed 's/\.c$/.obj/')
  echo "== CC $f =="
  "$CL_EXE" "${CFLAGS[@]}" /TC "/Fo$OBJ/$name" "$PROJ/$f"
  OBJS+=("$OBJ/$name")
done

echo "== RC resource =="
"$RC_EXE" /nologo /c 65001 "/I$PROJ/src/res" "/fo$OBJ/Reader.res" "$PROJ/src/res/Reader.rc"

echo "== LINK =="
mkdir -p "$PROJ/build"
"$LINK_EXE" /nologo /MACHINE:X64 /SUBSYSTEM:WINDOWS /OPT:REF /OPT:ICF \
  "/OUT:$PROJ/build/ReaderWTL.exe" "$OBJ/Reader.res" "${OBJS[@]}" \
  comctl32.lib shell32.lib user32.lib gdi32.lib advapi32.lib comdlg32.lib gdiplus.lib ole32.lib

echo "== RESULT =="
ls -l "$PROJ/build/ReaderWTL.exe"
