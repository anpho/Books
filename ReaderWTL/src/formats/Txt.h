// Txt.h - 纯文本（.txt/.text）格式插件：整本一次性载入
#pragma once
#include "IFormat.h"

namespace rd {

class TxtFormat : public IFormat {
public:
    const wchar_t *name() const override { return L"TXT"; }
    bool accepts(const String &path) const override;
    bool readMeta(const String &path, Archive *ar, Book &book) override;
    bool loadModel(const String &path, Archive *ar, Book &book) override;
};

} // namespace rd
