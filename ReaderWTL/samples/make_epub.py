# 生成测试用 EPUB（标准 ZIP 结构）
import zipfile, os

base = os.path.join(os.path.dirname(__file__), 'booksrc')
out = os.path.join(os.path.dirname(__file__), 'test.epub')
with zipfile.ZipFile(out, 'w') as z:
    z.writestr('mimetype', 'application/epub+zip', compress_type=zipfile.ZIP_STORED)
    for root, dirs, files in os.walk(base):
        for f in files:
            if f == 'mimetype':
                continue
            full = os.path.join(root, f)
            rel = os.path.relpath(full, base).replace(os.sep, '/')
            z.write(full, rel)
print('created', out, os.path.getsize(out), 'bytes')
