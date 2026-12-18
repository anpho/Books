// Tcr.h - TCR (.tcr) 格式插件：FBReader 8-Bit 字典流 + LZ77 变体兼容
#pragma once
#include "IFormat.h"

namespace rd {

class TcrFormat : public IFormat {
public:
    const wchar_t *name() const override { return L"TCR"; }
    bool accepts(const String &path) const override;
    bool readMeta(const String &path, Archive *ar, Book &book) override;
    bool loadModel(const String &path, Archive *ar, Book &book) override;
};

} // namespace rd
