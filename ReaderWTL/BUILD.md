# ReaderWTL 构建说明

纯 Win32 / WTL 离线电子书阅读器。静态链接，目标为单一 EXE。

## 环境
- Visual Studio 2022（v143 工具集），Windows SDK 10.0.26100.0（任意 Win10 SDK 均可）
- 目标系统：Windows 7+（工程定义 `_WIN32_WINNT=0x0601`）

## 依赖
- **zlib 1.3.1**：已 vendor 在 `3rdparty/zlib/`（仅 inflate 所需的 6 个 .c），**源码直接编译进 EXE**，无需单独安装。
- **WTL 10.0**：已 vendor 在 `3rdparty/wtl/Include/`（20 个头文件），无需安装 WTL。
- **ATL**：使用 VS2022 自带的 `VC/Tools/MSVC/<ver>/atlmfc/include`（Community 版即含）。

> **重要（已修复）**：zlib **不可**用 `Z_SOLO` 宏编译。`Z_SOLO` 模式下 `inflateInit2_()` 要求调用方自行提供 `zalloc`/`zfree`，否则返回 `Z_STREAM_ERROR`，表现为所有 deflate 压缩的 EPUB 报"无法读取书籍信息"（stored 的 EPUB 不受影响）。工程已移除 `Z_SOLO`，使用 zlib 自带的默认分配器。`zutil.c` 需要 `gzguts.h`（已 vendor）。

`vcpkg.json` 提供可选的 vcpkg 托管路径。若你已安装 vcpkg，可执行：
```
vcpkg install zlib:x64-windows-static
```
然后在 vcxproj 中把 zlib 源文件的编译项移除、改为链接 `zlib.lib` 并添加 vcpkg 的 static include/lib 目录。默认配置不依赖 vcpkg 即可构建。

## 构建
用 VS2022 打开 `ReaderWTL.sln`，选 `Release|x64` 生成。或命令行：
```
msbuild ReaderWTL.vcxproj /p:Configuration=Release /p:Platform=x64
```
产物：`x64\Release\ReaderWTL.exe`

编译关键开关（已在 vcxproj 设定）：
- `/MT`（静态 CRT）、`/O1`（最小体积）、`/GL` + `/OPT:REF` + `/OPT:ICF`
- `/utf-8`（中文注释源码）、`Z_SOLO`（zlib 独立编译）、`WINVER=0x0601`
- Manifest 启用 ComCtl v6 视觉样式 + Per-Monitor DPI

## 支持的格式
EPUB/OEB（流式懒加载）、FB2、TXT、HTML/XHTML、RTF、TCR、PDB/PalmDoc/MOBI/Plucker/EReader/ZTXT；
PDF/CHM 通过系统关联程序打开（不内嵌重依赖）。

## 设置项
原 FBReader 的全部本地设置项已登记在 `src/core/Settings.h`（66 项固定键 + 动态族），
存于注册表 `HKCU\Software\ReaderWTL`。网络/在线相关 17 项按需求剔除。

## 测试样本
`samples/test.epub`、`samples/test.txt` 可用于快速验证打开与排版。
`python samples/make_epub.py` 可重新生成 EPUB 样本。

## 已修复的两类真实 EPUB 问题
1. **打不开（"无法读取书籍信息"）**：zlib 不能用 `Z_SOLO` 编译（见上）。
2. **目录正常但正文空白**：EPUB spine 的前几章常是封面/书名/版权页（无正文段落）。
   `EpubFormat::loadModel()` 首次打开时会按 spine 顺序探测首个含实质正文的章节
   （累计正文 ≥ 40 字符，最多探测 12 章），不再停在空封面章。`samples/firstopen.cpp`
   是对应的命令行回归测试（模拟 GUI 首次打开流程）。

## UI 交互修复
- **目录单击切换**：`MainFrame::OnNotify` 处理 `NM_CLICK`（原仅双击）；TOC 节点 lParam 存索引，
  `snapshotTocChapters()` 在 readMeta 后快照章节归属，`navigateToToc()` 支持跨章跳转。
- **正文链接点击**：`ReaderView` 的 `LaidSpan` 透传 href，`hitTestLink()` 精确命中，
  通过 `onLinkClick` 回调给 MainFrame：http(s)/mailto 走 ShellExecuteW，EPUB 内链按
  文件名匹配 spine 章节并跳转。左右键均支持（右键不弹菜单）。
- **设置对话框**：三页控件重排进 Tab 客户区，静态标签全部有独立 ID 并随页显示/隐藏，
  消除重叠；字体/字号改为原生 ComboBox（字体用 EnumFontFamiliesEx 枚举系统 TrueType 字体）。
- **默认字号** 26 → 20（`Settings.h` 与 `ReaderView.h` 初始值同步）。

## 渲染与目录重构（第三轮）
- **图片显示**：用系统 GDI+（`gdiplus.dll`，动态链接不增静态体积）解码 `book.images` 中的字节并按原图宽高比绘制，图片独占一行、按 id 缓存；`vcxproj` 已加 `gdiplus.lib;ole32.lib`。
- **标题行重叠**：每行按行内最大字号计算实际行高（`lineMaxFH`），不再恒用基准行高。
- **目录语义分离**：`TocItem` 增加 `chapter`（恒定章节）/ `level`（层级）/ `anchor` 字段；`paragraph` 仅表示当前章内段落下标，`loadModel` 只为所属章重算，彻底解决"同项多次点击加载不同章"。
- **目录树**：只在打开书籍时构建一次；按 `level` 建立父子层级；翻页到底自动切章并选中对应目录节点（400ms 定时器同步选中态）。
- 回归脚本：`samples/firstopen.cpp`（首开正文）、`samples/toc_test.cpp`（目录稳定性）、`samples/image_test.cpp`（图片数据链路）。
