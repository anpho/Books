// Html.h - HTML/XHTML (.html/.htm/.xhtml) 格式插件：内建轻量 HTML 解析
#pragma once
#include "IFormat.h"

namespace rd {

class HtmlFormat : public IFormat {
public:
    const wchar_t *name() const override { return L"HTML"; }
    bool accepts(const String &path) const override;
    bool readMeta(const String &path, Archive *ar, Book &book) override;
    bool loadModel(const String &path, Archive *ar, Book &book) override;
};

} // namespace rd
