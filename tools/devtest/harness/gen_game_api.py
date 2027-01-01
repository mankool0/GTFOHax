#!/usr/bin/env python3
"""Pick the bindings the harness uses out of the mod's generated il2cpp headers."""
import re
import sys

*sources, appdata, out = sys.argv[1:]
code = "\n".join(open(src, encoding="utf-8").read() for src in sources)
used = set(re.findall(r"\bapp::(\w+)", code))
used_api = set(re.findall(r"\b(il2cpp_\w+)", code))

func = re.compile(r"DO_APP_FUNC\((0x\w+), (.+?), (\w+), (\(.*\))\);")
api = re.compile(r"DO_API\((.+?), (il2cpp_\w+), (\(.*\))\);")
typeinfo = re.compile(r"DO_TYPEDEF\((0x\w+), (\w+)\);")

decls, inits, found = [], [], set()
with open(f"{appdata}/il2cpp-functions.h", encoding="utf-8") as f:
    for line in f:
        m = func.match(line)
        if m and m[3] in used and m[3] not in found:
            found.add(m[3])
            decls.append(f"inline {m[2]} (*{m[3]}) {m[4]};")
            inits.append(f"    app::{m[3]} = reinterpret_cast<decltype(app::{m[3]})>(base + {m[1]});")
with open(f"{appdata}/il2cpp-types-ptr.h", encoding="utf-8") as f:
    for line in f:
        m = typeinfo.match(line)
        if m and f"{m[2]}__TypeInfo" in used:
            name = f"{m[2]}__TypeInfo"
            found.add(name)
            decls.append(f"inline {m[2]}__Class** {name};")
            inits.append(f"    app::{name} = reinterpret_cast<app::{m[2]}__Class**>(base + {m[1]});")

api_decls = []
with open(f"{appdata}/il2cpp-api-functions.h", encoding="utf-8") as f:
    for line in f:
        m = api.match(line)
        if m and m[2] in used_api:
            used_api.discard(m[2])
            api_decls.append(f"inline {m[1]} (*{m[2]}) {m[3]};")
            inits.append(f"    {m[2]} = reinterpret_cast<decltype({m[2]})>(base + {m[2]}_ptr);")
if used_api:
    sys.exit(f"no binding for: {sorted(used_api)}")

with open(out, "w", encoding="utf-8") as f:
    f.write("\n".join(api_decls) + "\nnamespace app\n{\n" + "\n".join(decls) + "\n}\n")
    f.write("inline void InitGameApi(uintptr_t base)\n{\n" + "\n".join(inits) + "\n}\n")
print(f"{len(inits)} bindings")
