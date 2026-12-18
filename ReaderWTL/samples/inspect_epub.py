# 诊断：检查 EPUB 内部结构与 readMeta 依赖的关键文件
import zipfile, sys, os

for path in sys.argv[1:]:
    print("=" * 70)
    print("FILE:", os.path.basename(path), os.path.getsize(path), "bytes")
    try:
        z = zipfile.ZipFile(path)
    except Exception as e:
        print("  ZIP open FAILED:", e)
        continue
    names = z.namelist()
    print("  entries:", len(names))
    # 关键文件
    for key in ("mimetype", "META-INF/container.xml"):
        print("  has", key, ":", key in names)
    # mimetype 内容
    if "mimetype" in names:
        print("  mimetype =", z.read("mimetype")[:80])
    # container.xml
    if "META-INF/container.xml" in names:
        c = z.read("META-INF/container.xml").decode("utf-8", "replace")
        print("  container.xml:")
        print("   ", c[:500].replace("\n", " "))
    # OPF
    opfs = [n for n in names if n.lower().endswith(".opf")]
    print("  .opf files:", opfs[:5])
    for opf in opfs[:1]:
        o = z.read(opf).decode("utf-8", "replace")
        print("  OPF head:", o[:300].replace("\n", " "))
        # 版本
        import re
        m = re.search(r'<package[^>]*version="([^"]+)"', o)
        print("  package version:", m.group(1) if m else "?")
        # spine/itemref
        print("  spine itemref count:", o.count("<itemref"))
    # 编码线索
    print("  first 5 names:", names[:5])
