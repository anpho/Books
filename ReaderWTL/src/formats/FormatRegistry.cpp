// FormatRegistry.cpp - 格式插件单例注册表：按注册顺序挑出首个 accepts 的插件。
// 所有权约定：插件实例由调用方（MainFrame 的 static 对象）持有，注册表只存裸指针，
// 不负责释放——因此析构不 delete，避免与栈对象双重释放。

#include "IFormat.h"

namespace rd {

FormatRegistry &FormatRegistry::instance() {
    static FormatRegistry reg;
    return reg;
}

FormatRegistry::FormatRegistry() {}

FormatRegistry::~FormatRegistry() {
    // 插件由调用方持有；此处不释放。
    m_formats.clear();
}

void FormatRegistry::registerFormat(IFormat *f) {
    if (!f) return;
    for (size_t i = 0; i < m_formats.size(); ++i)
        if (m_formats[i] == f) return;   // 去重
    m_formats.push_back(f);
}

IFormat *FormatRegistry::pick(const String &path) const {
    for (size_t i = 0; i < m_formats.size(); ++i) {
        if (m_formats[i] && m_formats[i]->accepts(path)) return m_formats[i];
    }
    return nullptr;
}

} // namespace rd
