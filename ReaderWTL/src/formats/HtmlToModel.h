// HtmlToModel.h - XHTML 到段落模型的共享转换（EPUB/HTML 复用，走 XmlHandler SAX）。

#pragma once
#include "../core/Common.h"
#include "../model/TextModel.h"

namespace rd {

// 解析 XHTML 字节流并追加段落到 out。baseName 是该文件在容器内的路径，
// 用于把 <img src> 解析成成员路径；图片以该路径为 id 登记到 book.images（占位，
// 字节由调用方按需读取）。<title> 在 book.title 为空时写入。
void htmlToModel(const AString &html, const AString &baseName,
                 Book &book, std::vector<Paragraph> &out);

// 以 base（当前文件完整路径）为基准解析 href，规范化 ./ 与 ../，
// 去掉 #/? 后缀，返回容器内相对路径；绝对 URL/data URI 原样返回。
AString resolveHref(const AString &base, const AString &href);

} // namespace rd
