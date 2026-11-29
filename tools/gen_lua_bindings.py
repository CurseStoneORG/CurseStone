#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-3.0-or-later
"""gen_lua_bindings.py — the F11 build-time generator (Python 3 stdlib
only). Reads the descriptor X-macros (src/plugin/api/
ApiDescriptor.h) and emits, into the BUILD directory (never committed):

  1. CsGeneratedBindings.cpp — one lua_CFunction trampoline per exposed
     method (typed conversions through descriptor/TypeTraits.h), the
     trusted + sandbox luaL_Reg tables, and the csApiDescriptor surface
     registry the parity test walks. The trampolines reference the real
     C++ members, so a member that disappears breaks the build (SDK
     parity at compile time).
  2. cursestone-luals.lua — the LuaLS autocompletion stub.
  3. api-surface.md — the per-class method table for docs.

Usage: gen_lua_bindings.py <ApiDescriptor.h> <out-dir>
"""
import os
import re
import sys

ENTRY_RE = re.compile(
    r"X\(\s*(\w+)\s*,\s*\"([^\"]+)\"\s*,\s*(Sandbox|Trusted)\s*,\s*"
    r"([^,]+?),\s*\(([^)]*)\)\s*,\s*(\w+)\s*\)",
    re.S,
)
# XB(Class, "lua", Cap, BridgeFn) — bridge rows reference a committed
# lua_CFunction directly (plugin/api/Bridges.h); everything else about
# the row (registration, capability, parity, stubs, docs) is generated.
BRIDGE_RE = re.compile(
    r"\bXB\(\s*(\w+)\s*,\s*\"([^\"]+)\"\s*,\s*(Sandbox|Trusted)\s*,\s*(\w+)\s*\)"
)
HIDE_RE = re.compile(r"CSX_HIDE\(\s*(\w+)\s*,\s*\"([^\"]+)\"\s*\)")
# Class properties: singleton tables (self = plugin context) and the
# legacy metatable whose __index chains to the generated table.
GLOBAL_RE = re.compile(r'CS_DESC_GLOBAL\(\s*(\w+)\s*,\s*"([^"]+)"\s*\)')
ALIAS_RE = re.compile(r'CS_DESC_ALIAS\(\s*(\w+)\s*,\s*"([^"]+)"\s*\)')
BLOCK_RE = re.compile(
    r"#define\s+CS_DESC_(\w+)\(X,\s*XB\)(.*?)(?=\n[ \t]*\n|\Z)", re.S
)

# Parameter type -> (lua check, C++ fetch). The descriptor vocabulary.
PUSH = {
    "std::string": "lua_pushlstring(L, v.c_str(), v.size())",
    "int64_t": "lua_pushinteger(L, (lua_Integer)v)",
    "int32_t": "lua_pushinteger(L, (lua_Integer)v)",
    "int16_t": "lua_pushinteger(L, (lua_Integer)v)",
    "int8_t": "lua_pushinteger(L, (lua_Integer)v)",
    "uint64_t": "lua_pushinteger(L, (lua_Integer)v)",
    "uint32_t": "lua_pushinteger(L, (lua_Integer)v)",
    "uint16_t": "lua_pushinteger(L, (lua_Integer)v)",
    "uint8_t": "lua_pushinteger(L, (lua_Integer)v)",
    "float": "lua_pushnumber(L, (lua_Number)v)",
    "double": "lua_pushnumber(L, (lua_Number)v)",
    "bool": "lua_pushboolean(L, v ? 1 : 0)",
    "void": None,
}

FETCH = {
    "std::string": ('luaL_checkstring(L, {i})', "std::string"),
    "int64_t": ('(int64_t)luaL_checkinteger(L, {i})', None),
    "int32_t": ('(int32_t)luaL_checkinteger(L, {i})', None),
    "int16_t": ('(int16_t)luaL_checkinteger(L, {i})', None),
    "int8_t": ('(int8_t)luaL_checkinteger(L, {i})', None),
    "uint64_t": ('(uint64_t)luaL_checkinteger(L, {i})', None),
    "uint32_t": ('(uint32_t)luaL_checkinteger(L, {i})', None),
    "uint16_t": ('(uint16_t)luaL_checkinteger(L, {i})', None),
    "uint8_t": ('(uint8_t)luaL_checkinteger(L, {i})', None),
    "float": ('(float)luaL_checknumber(L, {i})', None),
    "double": ('luaL_checknumber(L, {i})', None),
    "bool": ('(lua_toboolean(L, {i}) != 0)', None),
}


def parse_descriptor(path):
    # Comment-only lines carry the grammar documentation itself (XB/
    # GLOBAL/ALIAS examples) — strip them before scanning so prose can
    # never leak into the parsed surface.
    text = re.sub(r"(?m)^\s*//.*$", "", open(path).read())
    classes = {}   # Class -> {"methods": [...], "hidden": [...], ...}
    globals_ = {}  # Class -> global table name (singleton classes)
    aliases = {}   # Class -> legacy metatable name (handle classes)
    for m in GLOBAL_RE.finditer(text):
        globals_[m.group(1)] = m.group(2)
    for m in ALIAS_RE.finditer(text):
        aliases[m.group(1)] = m.group(2)
    for m in BLOCK_RE.finditer(text):
        body = m.group(2)
        # The entry's own class token keys the dict (the block name is
        # upper-case; the entries carry the real class).
        cls = None
        for e in ENTRY_RE.finditer(body):
            cls = classes.setdefault(e.group(1), {"methods": [], "hidden": []})
        for e in ENTRY_RE.finditer(body):
            # Macro line continuations leave backslashes inside the
            # captured groups: strip them and collapse the whitespace.
            params = e.group(5).replace("\\", " ")
            params = " ".join(params.split())
            cls["methods"].append({
                "lua": e.group(2),
                "cap": e.group(3),
                "ret": " ".join(e.group(4).replace("\\", " ").split()),
                "params": [p.strip() for p in params.split(",") if p.strip()],
                "member": e.group(6),
            })
        for b in BRIDGE_RE.finditer(body):
            cls = classes.setdefault(b.group(1), {"methods": [], "hidden": []})
            cls["methods"].append({
                "lua": b.group(2),
                "cap": b.group(3),
                "bridge": b.group(4),
            })
        for h in HIDE_RE.finditer(body):
            cls["hidden"].append(h.group(2))
    for name in globals_:
        classes.setdefault(name, {"methods": [], "hidden": []})
    for cls, data in classes.items():
        data["global"] = globals_.get(cls)
        data["alias"] = aliases.get(cls)
    return classes


def cpp_name(t):
    return t.replace(" ", "")


def emit_trampoline(cls, m):
    fn = f"cs_{cls.lower()}_{m['lua']}"
    params = m.get("params", [])
    # self = first handle argument (the object the method runs on).
    lines = [f"static int {fn}(lua_State* L) {{"]
    check_fn = {"Player": "check_player_handle", "World": "check_world",
                "Entity": "check_entity_self"}[cls]
    lines.append(f"    auto* self = csbind::{check_fn}(L, 1);")
    fetch = []
    for i, p in enumerate(params):
        idx = i + 2
        t = p.split()[0]
        if t in FETCH:
            expr, cast = FETCH[t]
            fetch.append(expr.format(i=idx))
        elif t == "Vec3":
            fetch.append(f"check_vec3(L, {idx})")
        elif t == "EntityRef":
            fetch.append(f"check_entity(L, {idx})")
        elif t == "PlayerPtr":
            fetch.append(f"check_player_handle(L, {idx})")
        elif t == "WorldPtr":
            fetch.append(f"check_world_handle(L, {idx})")
        elif t == "DamageApply":
            fetch.append(f"(entity::DamageApply)luaL_checkinteger(L, {idx})")
        else:
            raise SystemExit(f"unsupported parameter type {t!r} in {cls}.{m['lua']}")
    for i, p in enumerate(params):
        t = p.split()[0]
        name = p.split()[1] if len(p.split()) > 1 else f"a{i}"
        if t in FETCH and FETCH[t][1]:
            lines.append(f"    {FETCH[t][1]} {name} = {fetch[i]};")
        elif t in ("Vec3", "EntityRef", "PlayerPtr", "WorldPtr", "DamageApply") or \
                t.endswith(("_t",)) or t.startswith(("int", "uint", "float", "double", "bool")):
            lines.append(f"    auto {name} = {fetch[i]};")
        else:
            lines.append(f"    auto {name} = {fetch[i]};")
    args = ", ".join(p.split()[1] if len(p.split()) > 1 else f"a{i}"
                     for i, p in enumerate(params))
    ret = m["ret"]
    call = f"self->{m['member']}({args})"
    # The member call happens EXACTLY once (never inside a push
    # expression, which would run the call twice).
    if ret == "void":
        lines.append(f"    {call};")
        lines.append("    return 0;")
        lines.append("}")
        return "\n".join(lines), fn
    lines.append(f"    auto v = {call};")
    if ret in PUSH and PUSH[ret]:
        lines.append(f"    {PUSH[ret]};")
    elif ret == "Vec3":
        lines.append("    push_vec3(L, v);")
    elif ret == "EntityRef":
        lines.append("    push_entity(L, v);")
    elif ret == "WorldPtr":
        lines.append("    push_world_handle(L, borrow_world_shared(v));")
    elif ret == "DamageApply":
        lines.append("    lua_pushinteger(L, (lua_Integer)v);")
    else:
        raise SystemExit(f"unsupported return type {ret!r} in {cls}.{m['lua']}")
    lines.append("    return 1;")
    lines.append("}")
    return "\n".join(lines), fn


def main():
    if len(sys.argv) != 3:
        print(__doc__)
        return 2
    desc_path, out_dir = sys.argv[1:3]
    os.makedirs(out_dir, exist_ok=True)
    classes = parse_descriptor(desc_path)

    # ---- 1. generated C++ ----
    parts = [
        "// GENERATED by tools/gen_lua_bindings.py from descriptor/ApiDescriptor.h.",
        "// Lives in the build directory; do not edit, do not commit.",
        "#include \"plugin/api/BindRuntime.h\"",
        "#include \"plugin/api/TypeTraits.h\"",
        "#include \"plugin/api/Bridges.h\"",
        "#include \"world/World.h\"",
        "#include \"Player.h\"",
        "#include \"entity/Entity.h\"",
        "#include \"event/entity/EntityDamageEvent.h\"",
        "#include \"Server.h\"",
        "#include <array>",
        "",
        "namespace cursestone::plugin {",
        "namespace generated {",
        "using namespace csbind;",
        "",
    ]
    tables_tr, tables_sb, keys, aliases = [], [], [], []
    for cls, data in classes.items():
        cl = cls.lower()
        parts.append(f"// ---- {cls} ----")
        tr_names, sb_names = [], []
        for m in data["methods"]:
            if "bridge" in m:
                # Bridge row: the committed function goes straight into
                # the generated tables (declared in Bridges.h) — the
                # generator still owns registration, capability,
                # parity, stubs and docs for the row.
                row = f'    {{"{m["lua"]}", csbridge::{m["bridge"]}}},'
            else:
                code, fn = emit_trampoline(cls, m)
                parts.append(code)
                parts.append("")
                row = f'    {{"{m["lua"]}", {fn}}},'
            if m["cap"] == "Trusted":
                tr_names.append(row)
            else:
                tr_names.append(row)
                sb_names.append(row)
        parts.append("static const luaL_Reg k%sTrusted[] = {" % cls)
        parts.extend(tr_names or ["    {nullptr, nullptr},"])
        parts.append("    {nullptr, nullptr},")
        parts.append("};")
        parts.append("static const luaL_Reg k%sSandbox[] = {" % cls)
        parts.extend(sb_names or ["    {nullptr, nullptr},"])
        parts.append("    {nullptr, nullptr},")
        parts.append("};")
        parts.append("")
        if data.get("global"):
            # Singleton table: registered as the Lua global itself; a
            # sandboxed VM gets only the Sandbox rows (hidden, not
            # stubbed). Surface key for the parity walk = global name.
            tables_tr.append("    registerGlobalApiTable(L, \"%s\", generated::k%sTrusted, generated::k%sSandbox);"
                             % (data["global"], cls, cls))
            tables_sb.append("    registerGlobalApiTable(L, \"%s\", nullptr, generated::k%sSandbox);"
                             % (data["global"], cls))
            keys.append("    registerMethodKey(L, \"%s\", \"%s\");" % (cls, data["global"]))
        else:
            meta = {"World": "csbind::kWorldGenMeta", "Player": "csbind::kPlayerGenMeta",
                    "Entity": "csbind::kEntityGenMeta"}[cls]
            tables_tr.append("    registerGeneratedTable(L, %s, generated::k%sTrusted, generated::k%sSandbox);"
                             % (meta, cls, cls))
            tables_sb.append("    registerGeneratedTable(L, %s, nullptr, generated::k%sSandbox);"
                             % (meta, cls))
            keys.append("    registerMethodKey(L, \"%s\", \"cs.%s\");" % (cls, cls.lower()))
        if data.get("alias"):
            aliases.append("    linkLegacyAlias(L, \"%s\", csbind::k%sGenMeta);"
                           % (data["alias"], cls))
        parts.append("")

    for cls, data in classes.items():
        parts.append("static const MethodInfo kSurface%s[] = {" % cls)
        for m in data["methods"]:
            parts.append('    MethodInfo{"%s", %d},'
                         % (m["lua"], 1 if m["cap"] == "Trusted" else 0))
        parts.append("    MethodInfo{nullptr, 0},")
        parts.append("};")
        parts.append("")

    parts.append("""} // namespace generated

// ---- the csApi handle getters -------------------------------------------
// How Lua OBTAINS a generated handle: csApi.defaultWorld() / .worlds() /
// .getPlayer(name) / .getOnlinePlayers(). Hand-shaped once here (the
// descriptor describes METHOD surfaces, not the server lookup).
static int csapi_defaultworld(lua_State* L) {
    auto* w = Server::getInstance().getDefaultWorld();
    if (!w) {
        lua_pushnil(L);
        return 1;
    }
    csbind::push_world_handle(L, w->shared_from_this());
    return 1;
}

static int csapi_worlds(lua_State* L) {
    auto worlds = Server::getInstance().getWorlds();
    lua_createtable(L, (int)worlds.size(), 0);
    int i = 1;
    for (world::World* w : worlds) {
        csbind::push_world_handle(L, w->shared_from_this());
        lua_rawseti(L, -2, i++);
    }
    return 1;
}

static int csapi_getplayer(lua_State* L) {
    const char* name = luaL_checkstring(L, 1);
    for (auto& p : Server::getInstance().playersSnapshotRef()) {
        if (p && !p->isPendingRemoval() && p->getName() == name) {
            csbind::push_player_handle(L, p);
            return 1;
        }
    }
    lua_pushnil(L);
    return 1;
}

static int csapi_getonlineplayers(lua_State* L) {
    const auto& players = Server::getInstance().playersSnapshotRef();
    lua_createtable(L, (int)players.size(), 0);
    int i = 1;
    for (auto& p : players) {
        if (p && !p->isPendingRemoval())
            csbind::push_player_handle(L, p);
        else
            lua_pushnil(L);
        lua_rawseti(L, -2, i++);
    }
    return 1;
}

static const luaL_Reg kCsApiF[] = {
    {"defaultWorld", csapi_defaultworld},
    {"worlds", csapi_worlds},
    {"getPlayer", csapi_getplayer},
    {"getOnlinePlayers", csapi_getonlineplayers},
    {nullptr, nullptr},
};

// The generated binder: called with the plugin's trusted flag after the
// manual metatables exist. Trusted plugins get every method; sandboxed
// plugins get only the Sandbox rows (a capability they lack HIDES the
// method). Also registers the descriptor surface for the parity test.
void bindGenerated(lua_State* L, bool trusted) {
    lua_getglobal(L, "csApi");
    if (!lua_istable(L, -1)) {
        lua_pop(L, 1);
        lua_newtable(L);
        luaL_setfuncs(L, kCsApiF, 0);
        lua_setglobal(L, "csApi");
    }
    if (trusted) {
%s
    } else {
%s
    }
%s
%s
}

} // namespace cursestone::plugin""" % (
        "\n".join(tables_tr),
        "\n".join(tables_sb),
        "\n".join(keys),
        "\n".join('    registerDescriptorSurface(L, "%s", generated::kSurface%s);'
                  % (c, c) for c in classes)
        + ("\n" + "\n".join(aliases) if aliases else ""),
    ))
    open(os.path.join(out_dir, "CsGeneratedBindings.cpp"), "w").write("\n".join(parts) + "\n")

    # ---- 2. LuaLS stub ----
    stub = ["---@meta", "-- GENERATED by tools/gen_lua_bindings.py — LuaLS autocompletion stub.", ""]
    for cls, data in classes.items():
        owner = data.get("global") or cls.lower()
        sep = "." if data.get("global") else ":"
        stub.append(f"-- {cls}" + (" (global table)" if data.get("global") else ""))
        for m in data["methods"]:
            if "bridge" in m:
                stub.append(f"--- {cls}.{m['lua']}(...)"
                            + (" [trusted only]" if m["cap"] == "Trusted" else "")
                            + " — bridge surface")
                stub.append(f"function {owner}{sep}{m['lua']}(...) end")
                continue
            params = ", ".join(p.split()[1] for p in m["params"])
            stub.append(f"--- {cls}.{m['lua']}({params})"
                        + (" [trusted only]" if m["cap"] == "Trusted" else ""))
            ret = m["ret"] if m["ret"] != "void" else "nil"
            stub.append(f"function {owner}{sep}{m['lua']}({params}) end -- returns {ret}")
        for h in data["hidden"]:
            stub.append(f"--- {cls}.{h} is deliberately NOT exposed to Lua")
        stub.append("")
    open(os.path.join(out_dir, "cursestone-luals.lua"), "w").write("\n".join(stub) + "\n")

    # ---- 3. docs ----
    docs = ["<!-- GENERATED by tools/gen_lua_bindings.py -->",
            "# Generated API surface (descriptor)", ""]
    for cls, data in classes.items():
        docs.append(f"## {cls}" + (f" — global `{data['global']}`"
                                     if data.get("global") else ""))
        docs.append("")
        docs.append("| Lua name | Capability | Signature |")
        docs.append("| -------- | ---------- | --------- |")
        for m in data["methods"]:
            if "bridge" in m:
                docs.append(f"| `{m['lua']}` | {m['cap']} | bridge `{m['bridge']}` |")
                continue
            params = ", ".join(p.split()[0] for p in m["params"])
            docs.append(f"| `{m['lua']}` | {m['cap']} | `{params} -> {m['ret']}` |")
        for h in data["hidden"]:
            docs.append(f"| `{h}` | hidden | deliberately not exposed |")
        docs.append("")
    open(os.path.join(out_dir, "api-surface.md"), "w").write("\n".join(docs) + "\n")

    print(f"generated: {len(classes)} classes, "
          f"{sum(len(d['methods']) for d in classes.values())} methods -> {out_dir}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
