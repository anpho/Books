// Archive.h - 归档容器抽象（EPUB = ZIP）。随机读 + 懒解压。
#pragma once
#include "../core/Common.h"

namespace rd {

// 按成员名随机读取的只读容器。实现：ZipArchive(ZIP/raw-deflate via zlib)。
// 关键性能约束：open() 只解析中央目录建立索引（O(n) 目录项，不触碰内容），
// readEntry() 只对该成员做一次 inflate。这保证 EPUB 秒开。
class Archive {
public:
    virtual ~Archive() {}
    virtual bool open(const String &path) = 0;
    virtual bool has(const AString &name) const = 0;
    // 读取单个成员全部字节（按需解压，带 LRU 小缓存）
    virtual bool readEntry(const AString &name, AString &out) = 0;
    // 只读成员前若干字节（用于编码探测/OPF 定位，避免整成员读）
    virtual bool readEntryPrefix(const AString &name, size_t maxBytes, AString &out) = 0;
    virtual const std::vector<AString> &names() const = 0;
    // 找第一个匹配后缀的成员（大小写无关）
    virtual bool findBySuffix(const AString &suffix, AString &out) const = 0;
};

// 工厂：检测到 ZIP 魔数(PK\x03\x04)返回 ZipArchive，否则返回 nullptr
Archive *openArchive(const String &path);

} // namespace rd
