// SystemFmt.h - 系统能力兜底：PDF/CHM 交给系统关联程序打开（用户决策：不内嵌重依赖）
#pragma once
#include "IFormat.h"

namespace rd {

class PdfFormat : public IFormat {
public:
    const wchar_t *name() const override { return L"PDF(系统)"; }
    bool accepts(const String &path) const override;
    bool readMeta(const String &path, Archive *ar, Book &book) override;
    bool loadModel(const String &path, Archive *ar, Book &book) override;
};

class ChmFormat : public IFormat {
public:
    const wchar_t *name() const override { return L"CHM(系统)"; }
    bool accepts(const String &path) const override;
    bool readMeta(const String &path, Archive *ar, Book &book) override;
    bool loadModel(const String &path, Archive *ar, Book &book) override;
};

// 调用系统 Shell 关联打开；返回是否成功
bool shellOpen(const String &path);

} // namespace rd
