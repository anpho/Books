// Xml.h - 轻量 XML SAX 读取器（手写，替代 expat，省 ~150KB）
// 只实现阅读所需子集：元素/属性/文本/CDATA/实体/声明/注释，UTF-8/UTF-16。
#pragma once
#include "Common.h"
#include <map>

namespace rd {

class XmlHandler {
public:
    virtual ~XmlHandler() {}
    virtual void startElement(const AString &tag, const std::map<AString, AString> &attrs) = 0;
    virtual void endElement(const AString &tag) = 0;
    virtual void characters(const AString &text) = 0;
};

// 属性取值助手（大小写敏感，XML 标准）
inline AString attr(const std::map<AString, AString> &a, const char *key) {
    auto it = a.find(key);
    return it == a.end() ? AString() : it->second;
}

// 解析 UTF-8/UTF-16 编码的 XML 字节流。
// 输入必须是完整文档字节（调用方已从 Archive/文件读入）。
bool parseXml(const AString &bytes, XmlHandler &handler, AString *error = nullptr);

} // namespace rd
