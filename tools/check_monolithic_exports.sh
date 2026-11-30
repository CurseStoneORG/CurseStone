#!/bin/sh
# check_monolithic_exports.sh — F15 gate for the monolithic build.
#
# In monolithic mode (CURSESTONE_MONOLITHIC=ON) there is no
# libcursestone-sdk: the whole core is linked INSIDE the CurseStone
# executable and plugins dlopen-resolve every SDK symbol against it. That
# only works if the executable's dynamic symbol table really carries the
# CS_API surface — the exported functions, the public classes' vtables
# and their typeinfo (subclassing, dynamic_cast and cross-DSO catch all
# compare typeinfo objects across the boundary).
#
#   tools/check_monolithic_exports.sh <CurseStone-executable>
#
# Verifies a representative sample of each required category with
# nm -D --defined-only (demangled), and asserts the executable no longer
# NEEDs the SDK shared library (split-mode leftovers would silently
# change the load story). CI runs it right after the ELF builds.
#
# POSIX sh only: the Linux x86_64 CI job is a container job whose run
# steps execute with /bin/sh — no arrays, no herestrings.
set -eu

BIN="${1:?usage: check_monolithic_exports.sh <CurseStone-executable>}"

if [ ! -f "$BIN" ]; then
    echo "check_monolithic_exports: '$BIN' is not a file" >&2
    exit 1
fi

if ! command -v nm >/dev/null 2>&1 || ! command -v readelf >/dev/null 2>&1; then
    echo "check_monolithic_exports: nm/readelf not found (install binutils)" >&2
    exit 1
fi

# Representative sample of the CS_API surface (nm -D -C demangles):
#   - one CS_API singleton accessor per manager,
#   - vtable + typeinfo of the plugin base class every external plugin
#     subclasses,
#   - typeinfo of the polymorphic core bases used across the boundary
#     (events, cancellables) and of a real core class a plugin
#     subclasses (the entity hierarchy the F10 probe exercises).
REQUIRED='
cursestone::plugin::PluginManager::get()
cursestone::Server::getInstance()
cs::Server::unloadWorld(
cs::Plugin::~Plugin()
vtable for cs::Plugin
typeinfo for cs::Plugin
typeinfo for cursestone::event::Event
typeinfo for cursestone::event::Cancellable
vtable for cursestone::entity::Entity
typeinfo for cursestone::entity::Entity
'

echo "check_monolithic_exports: $BIN"
SYMTAB=$(nm -D --defined-only -C "$BIN" 2>/dev/null || true)

while IFS= read -r sym; do
    [ -n "$sym" ] || continue
    if printf '%s\n' "$SYMTAB" | grep -qF "$sym"; then
        echo "  OK   $sym"
    else
        echo "  FAIL $sym — not exported by the executable" >&2
        echo "check_monolithic_exports: FAILED — the plugin surface is not fully exported." >&2
        exit 1
    fi
done <<EOF
$REQUIRED
EOF

if readelf -d "$BIN" | grep -q 'libcursestone-sdk'; then
    echo "  FAIL the executable still NEEDs libcursestone-sdk — this is a" >&2
    echo "       split-mode link, not a monolithic one" >&2
    exit 1
fi
echo "  OK   no NEEDED dependency on libcursestone-sdk"
echo "check_monolithic_exports: OK — the executable exports the CS_API surface"
