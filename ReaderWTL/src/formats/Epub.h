// Epub.h - EPUB/ZIP 格式插件：readMeta 秒开、loadModel 按章懒加载正文。

#pragma once
#include "IFormat.h"

#include <map>
#include <vector>

namespace rd {

class EpubFormat : public IFormat {
public:
    const wchar_t *name() const override { return L"EPUB"; }
    bool accepts(const String &path) const override;
    bool readMeta(const String &path, Archive *ar, Book &book) override;
    bool loadModel(const String &path, Archive *ar, Book &book) override;

private:
    // book.path -> 每个 toc 项所属的章节序号（readMeta 暂存，loadModel 换算成段落下标）
    std::map<String, std::vector<int> > m_tocChapters;
};

// 供 FormatRegistry / 调用方注册：返回一个新的插件实例（由注册表负责释放）。
IFormat *createEpubFormat();

} // namespace rd
