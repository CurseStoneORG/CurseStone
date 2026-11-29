/* LegacyShell.c — a bare shared library with NO CurseStone SDK entry
 * symbols (what an old legacy-C-ABI plugin looks like after the C ABI
 * v1 removal). The plugin_api driver copies it into the plugins dir and
 * asserts the loader refuses it with the actionable 1008 diagnostic. */
int legacy_shell_marker(int x) {
    return x + 1;
}
