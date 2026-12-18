// Pdb.h - PDB/PRC/MOBI (.pdb/.prc/.mobi) 格式插件：PalmDoc 解压 + HTML 去标签
#pragma once
#include "IFormat.h"

namespace rd {

class PdbFormat : public IFormat {
public:
    const wchar_t *name() const override { return L"PDB"; }
    bool accepts(const String &path) const override;
    bool readMeta(const String &path, Archive *ar, Book &book) override;
    bool loadModel(const String &path, Archive *ar, Book &book) override;
};

} // namespace rd
