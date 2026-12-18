// IFormat.h - 格式插件接口（对齐原 FormatPlugin 的 accepts/readMetaInfo/readModel）
#pragma once
#include "../model/TextModel.h"

namespace rd {

class Archive;   // archive/Archive.h，ZIP/EPUB 容器

// 格式插件统一接口。刻意保持三个方法，映射原 FormatPlugin：
//   accepts      <- acceptsFile
//   readMeta     <- readMetaInfo
//   loadModel    <- readModel
// 所有插件不得访问网络（在线模块已整体剔除）。
class IFormat {
public:
    virtual ~IFormat() {}
    virtual const wchar_t *name() const = 0;

    // 仅按扩展名与文件头魔数判定，不读取正文
    virtual bool accepts(const String &path) const = 0;

    // 读取元数据(title/author/language)、目录、章节映射。必须快：
    // EPUB 只解析 container.xml + OPF，不解析任何 XHTML 正文。
    virtual bool readMeta(const String &path, Archive *ar, Book &book) = 0;

    // 加载正文。lazy=true 时只加载 book.loadedChapter 指定章节。
    virtual bool loadModel(const String &path, Archive *ar, Book &book) = 0;
};

// 由格式注册表按路径选择插件
class FormatRegistry {
public:
    static FormatRegistry &instance();
    void registerFormat(IFormat *f);
    IFormat *pick(const String &path) const;   // 返回内部持有指针，不负责释放
    const std::vector<IFormat *> &all() const { return m_formats; }
    ~FormatRegistry();
private:
    FormatRegistry();
    std::vector<IFormat *> m_formats;
};

} // namespace rd
