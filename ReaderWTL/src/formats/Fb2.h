// Fb2.h - FictionBook 2 (.fb2) 格式插件：SAX 解析 + 嵌套章节目录
#pragma once
#include "IFormat.h"

namespace rd {

class Fb2Format : public IFormat {
public:
    const wchar_t *name() const override { return L"FB2"; }
    bool accepts(const String &path) const override;
    bool readMeta(const String &path, Archive *ar, Book &book) override;
    bool loadModel(const String &path, Archive *ar, Book &book) override;
};

} // namespace rd
