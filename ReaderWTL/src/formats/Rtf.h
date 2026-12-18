// Rtf.h - 富文本 (.rtf) 格式插件：极简 RTF 文本提取
#pragma once
#include "IFormat.h"

namespace rd {

class RtfFormat : public IFormat {
public:
    const wchar_t *name() const override { return L"RTF"; }
    bool accepts(const String &path) const override;
    bool readMeta(const String &path, Archive *ar, Book &book) override;
    bool loadModel(const String &path, Archive *ar, Book &book) override;
};

} // namespace rd
