"""Derive GLES call shapes from Clang's ARM64 header AST, not guessed registers."""
from pathlib import Path
import json
import re

root = Path(__file__).resolve().parent.parent
nodes = json.loads((root / "evidence/gles-header-ast.json").read_text())["inner"]
aliases = {n["name"]: n["type"].get("desugaredQualType", n["type"]["qualType"])
           for n in nodes if n.get("kind") == "TypedefDecl" and "name" in n and "type" in n}
def canonical(text):
    for _ in range(20):
        new = re.sub(r"\b[A-Za-z_][A-Za-z_0-9]*\b", lambda m: aliases.get(m[0], m[0]), text)
        if new == text:
            return text.strip()
        text = new
    raise ValueError(text)
def shape(text):
    text = canonical(text)
    if "*" in text or "[" in text:
        return "i", 8, text
    text = re.sub(r"\b(const|volatile|restrict)\b", "", text).strip()
    if text == "float": return "f", 4, text
    if text == "double": return "d", 8, text
    if text in ("char", "unsigned char", "signed char", "_Bool"): return "i", 1, text
    if text in ("short", "unsigned short", "short int", "unsigned short int"): return "i", 2, text
    if text in ("int", "unsigned int", "unsigned"): return "i", 4, text
    if text in ("long", "unsigned long", "long long", "unsigned long long"): return "i", 8, text
    raise ValueError(text)
def entry(result, args):
    out = [shape(t) for t in args]
    result = canonical(result)
    ret = "void" if result == "void" else {("f", 4): "float", ("d", 8): "double", ("i", 1): "i32", ("i", 2): "i32", ("i", 4): "i32", ("i", 8): "i64"}[shape(result)[:2]]
    return dict(argc=len(out), args="".join(t[0] for t in out), sizes=[t[1] for t in out],
                ctypes=[t[2] for t in out], cret=result, ret=ret, va=0, blk=[],
                fnp=[i for i, t in enumerate(args) if "(*" in canonical(t).replace(" ", "")])
path = root / "repaired-source/candidate/sigdb.json"
database = json.loads(path.read_text())
added = {}
refused = {}
for node in nodes:
    name = node.get("name", "")
    if node.get("kind") != "FunctionDecl" or not re.match(r"^gl[A-Z]", name): continue
    args = [n["type"].get("desugaredQualType", n["type"]["qualType"]) for n in node.get("inner", []) if n.get("kind") == "ParmVarDecl"]
    result = node["type"]["qualType"].split("(", 1)[0].strip()
    try: added[name] = entry(result, args)
    except ValueError as error: refused[name] = str(error)
# ABI declarations match CVOpenGLESTextureCache.h. In particular, the 12-arg
# import packs its ninth and tenth 32-bit arguments into one ARM stack word.
cv = {
    "CVOpenGLESTextureCacheCreate": ("int", ["void *"] * 5),
    "CVOpenGLESTextureCacheCreateTextureFromImage": ("int", ["void *"] * 4 + ["unsigned int", "int", "int", "int", "unsigned int", "unsigned int", "unsigned long", "void *"]),
    "CVOpenGLESTextureCacheFlush": ("void", ["void *", "unsigned long"]),
    "CVOpenGLESTextureGetName": ("unsigned int", ["void *"]),
    "CVOpenGLESTextureGetTarget": ("unsigned int", ["void *"]),
    "CVOpenGLESTextureGetTypeID": ("unsigned long", []),
    "CVOpenGLESTextureCacheGetTypeID": ("unsigned long", [])
}
for name, (result, args) in cv.items(): added[name] = entry(result, args)
imports = {x["name"][1:] for x in json.loads((root / "evidence/gles-imports.json").read_text()) if x["name"].startswith("_gl")}
assert not (imports - added.keys()), imports - added.keys()
database.update(added)
path.write_text(json.dumps(database, indent=0, sort_keys=True) + "\n")
(root / "evidence/gles-signatures.json").write_text(json.dumps({"entries_derived": len(added), "app_gl_imports_covered": len(imports), "refused_unused_declarations": refused}, indent=2))
print(len(added), "GLES/Video signatures;", len(imports), "actual app GL imports covered")
