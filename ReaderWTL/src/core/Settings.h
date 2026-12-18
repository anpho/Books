// Settings.h - 设置系统。保留 FBReader 全部本地设置项（网络项已剔除）。
// 存储：HKCU\Software\ReaderWTL，分组映射原 group（LookAndFeel/Options/Colors...）。
#pragma once
#include "Common.h"
#include <map>

namespace rd {

// 保留的设置项定义（key 采用 "Group/Name"，与原 FBReader 语义一一对应）
struct SettingDef {
    const wchar_t *key;
    int            type;   // 0=bool 1=int 2=string 3=color
    const wchar_t *def;    // 默认值字符串
};

// 全部本地设置项（66 项固定键 + 动态族由调用方按需读写）
static const SettingDef kSettings[] = {
    // 字体/排版 (Style)
    {L"Style/fontFamily",       2, L""},
    {L"Style/fontSize",         1, L"20"},
    {L"Style/bold",             0, L"0"},
    {L"Style/italic",           0, L"0"},
    {L"Style/alignment",        1, L"3"},       // ALIGN_JUSTIFY
    {L"Style/lineSpacing",      2, L"1.4"},     // 用 string 存浮点
    {L"Style/lineSpacingPercent",1, L"140"},
    {L"Style/autoHyphenation",  0, L"1"},
    {L"Style/useCustomFonts",   0, L"0"},
    // 页边距
    {L"Options/LeftMargin",     1, L"4"},
    {L"Options/RightMargin",    1, L"4"},
    {L"Options/TopMargin",      1, L"0"},
    {L"Options/BottomMargin",   1, L"4"},
    // 颜色
    {L"Colors/Background",      3, L"16777215"}, // 0xFFFFFF
    {L"Colors/Text",            3, L"0"},
    {L"Colors/Hyperlink",       3, L"11824673"}, // 33,96,180
    {L"Colors/ExternalHyperlink",3,L"11824673"},
    {L"Colors/BookHyperlink",   3, L"8386327"},  // 23,68,128
    {L"Colors/SelectionBackground",3,L"12743458"},// 82,131,194
    {L"Colors/SelectedText",    3, L"16754044"}, // 60,139,255
    {L"Colors/TreeLines",       3, L"8355711"},  // 127,127,127
    // 指示器
    {L"Indicator/Type",         1, L"0"},
    {L"Indicator/TouchSensitive",0, L"1"},
    {L"Indicator/PositionText", 0, L"0"},
    {L"Indicator/Time",         0, L"0"},
    {L"Indicator/Color",        3, L"8355711"},
    {L"Indicator/Height",       1, L"16"},
    {L"Indicator/Offset",       1, L"3"},
    {L"Indicator/FontSize",     1, L"14"},
    {L"Indicator/ShowTOCMarks", 0, L"0"},
    {L"Options/IsSelectionEnabled",0,L"1"},
    // 滚动/翻页/系统
    {L"Options/QuitOnCancel",   0, L"0"},
    {L"Scrollings/Delay",       1, L"100"},
    {L"SmallScrolling/LinesToScroll",1,L"1"},
    {L"LargeScrolling/LinesToKeep",1,L"0"},
    {L"TapScrolling/Enabled",   0, L"1"},
    {L"TapScrolling/FingerOnly",0, L"1"},
    {L"Keys/UseSeparateBindings",0,L"0"},
    {L"Dictionary/SingleClick", 0, L"0"},
    {L"PreferencesDialog/LastOpened",2,L""},
    {L"Rotation/Angle",         1, L"1"},
    {L"State/Angle",            1, L"0"},
    {L"Keyboard/FullControl",   0, L"0"},
    {L"Config/AutoSave",        0, L"1"},
    {L"Config/Timeout",         1, L"30"},
    {L"Options/KeyDelay",       1, L"250"},
    // 本地搜索
    {L"Search/Backward",        0, L"0"},
    {L"Search/IgnoreCase",      0, L"1"},
    {L"Search/WholeText",       0, L"0"},
    {L"Search/ThisSectionOnly", 0, L"0"},
    {L"Search/Pattern",         2, L""},
    // 书架/格式/TXT
    {L"Options/BookPath",       2, L""},
    {L"Options/ScanSubdirs",    0, L"0"},
    {L"Options/CollectAllBooks",0, L"0"},
    {L"Format/AutoDetect",      0, L"1"},
    {L"Format/DefaultLanguage", 2, L""},
    {L"Format/DefaultEncoding", 2, L"UTF-8"},
    // 外部程序（保留配置，功能仅本地启动）
    {L"Programs/Enabled",       0, L"1"},
    {L"OpenFileDialog/Directory",2,L""},
    {L"OpenFileDialog/File",    2, L""},
    // 窗口位置
    {L"Window/XPosition",       1, L"10"},
    {L"Window/YPosition",       1, L"10"},
    {L"Window/Width",           1, L"800"},
    {L"Window/Height",          1, L"600"},
    {L"Window/WindowState",     1, L"0"},
    {L"Version/FBReaderVersion",2, L"0"},
};

class Settings {
public:
    static Settings &instance();

    void load();   // 读取注册表，缺失项填默认值
    void save();   // 写回注册表（AutoSave 关闭时不自动写）

    bool     getBool(const wchar_t *key) const;
    int      getInt(const wchar_t *key) const;
    double   getDouble(const wchar_t *key) const;
    String   getString(const wchar_t *key) const;
    COLORREF getColor(const wchar_t *key) const; // 保存为 0x00BBGGRR

    void setBool(const wchar_t *key, bool v);
    void setInt(const wchar_t *key, int v);
    void setDouble(const wchar_t *key, double v);
    void setString(const wchar_t *key, const String &v);
    void setColor(const wchar_t *key, COLORREF v);

private:
    Settings();
    std::map<String, String> m_values;
    static const wchar_t *kRoot;   // L"Software\\ReaderWTL"
};

} // namespace rd
