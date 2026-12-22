/*
 _____                     _____ _
/  __ \                   /  ___| |
| /  \/_   _ _ __ ___  ___\ `--.| |_ ___  _ __   ___
| \__/\ |_| | |  \__ \  __/\__/ / || (_) | | | |  __/
 \____/\__,_|_|  |___/\___\____/ \__\___/|_| |_|\___|

 * CurseStone | Open Source Server Software
 *
 * Copyright (C) 2026 CurseStoneORG
 *
 * Developed by CurseStoneORG.
 * Built for an open and extensible Minecraft server ecosystem.
 *
 * Licensed under the GNU Lesser General Public License v3.0 or later.
 * You may study, modify, and redistribute this software under its license.
 *
 * License: https://www.gnu.org/licenses/lgpl-3.0.html
 * Repository: https://github.com/CurseStoneORG/CurseStone
 *
 */
// SPDX-License-Identifier: LGPL-3.0-or-later

// CurseStone C plugin API (CURSESTONE_C_API_MAJOR.MINOR).
//
// The server hands one CsServerApi table to cursestone_plugin_entry()
// right after the library is opened. The whole boundary is plain C: no
// STL types, no classes and no exceptions cross it, so the table works
// from any compiler and any runtime configuration.
//
// VERSIONING: the table is APPEND-ONLY. Fields are never removed,
// reordered or repurposed; new functions are added at the end. A plugin
// that uses a function beyond the fields it was built with must check
// the table covers it first:
//
//   if (api->size > offsetof(CsServerApi, someNewerField))
//       api->someNewerField(...);
//
// The server stamps size with sizeof(CsServerApi) of ITS header set and
// versionMajor/versionMinor with its plugin API version. The plugin's
// entry point returns 0 when the major differs (see below); minor bumps
// stay compatible because only appends ride on them.
//
// HANDLES: CsPlayer*/CsWorld*/CsEntity* are opaque generation-stamped
// handles, never bare object pointers. When the backing object dies
// (player quit, world unload, entity despawn) every handle handed out
// before that moment expires: the next call through an expired handle
// returns 0 / NULL / writes "" instead of dereferencing freed memory.
// CsEvent* is dispatch-scoped: valid only inside the event callback that
// received it. CsCommandSender* is invocation-scoped: valid only inside
// the command callback. CsPlugin* stays valid from entry until disable.
//
// THREADS: plugin callbacks and every table function run on the main
// server thread; keep data shared with other threads synchronized on the
// plugin side. Command callbacks are deferred one tick by the server so
// they always fire on the main thread.
//
// A minimal plugin exports the entry point and fills the callbacks:
//
//   #include <cursestone/cursestone_api.h>
//
//   static const CsServerApi* g_api;
//
//   static int onLoad(CsPlugin* plugin) {
//       g_api->logInfo(plugin, "loaded");
//       return 1;
//   }
//   static int onEnable(CsPlugin* plugin) {
//       (void)plugin;
//       return 1;
//   }
//   static void onDisable(CsPlugin* plugin) {
//       (void)plugin;
//   }
//
//   CURSESTONE_PLUGIN_EXPORT int cursestone_plugin_entry(
//       const CsServerApi* api, CsPlugin* plugin, CsPluginCallbacks* cb) {
//       if (api->versionMajor != CURSESTONE_C_API_MAJOR)
//           return 0;
//       g_api = api;
//       cb->size = sizeof(CsPluginCallbacks);
//       cb->onLoad = onLoad;
//       cb->onEnable = onEnable;   // every hook may be NULL instead
//       cb->onDisable = onDisable;
//       cb->userData = NULL;       /* plugin-private pointer */
//       return 1;
//   }
//
// The optional cursestone_plugin_info() export declares the metadata the
// loader reads before any plugin code runs (name, version, author and
// the dependency lists that order loading).
#pragma once

#include <stdint.h>

/** @brief The C plugin API major this header implements. The plugin's
 *  entry point compares it against CsServerApi::versionMajor and returns
 *  0 on a mismatch. */
#define CURSESTONE_C_API_MAJOR 2

/** @brief The C plugin API minor this header implements. Minor bumps
 *  only append table fields; a plugin built against a lower minor runs
 *  unchanged against a higher one. */
#define CURSESTONE_C_API_MINOR 1

/** @brief The export attribute plugins put on their two entry symbols.
 *  Plugin builds compile with hidden visibility (the portable builder
 *  passes -fvisibility=hidden), so both cursestone_plugin_entry and
 *  cursestone_plugin_info must carry this or the loader never finds
 *  them. */
#if defined(_WIN32)
    #define CURSESTONE_PLUGIN_EXPORT __declspec(dllexport)
#else
    #define CURSESTONE_PLUGIN_EXPORT __attribute__((visibility("default")))
#endif

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Opaque handle to the calling plugin, handed to every callback
 *  and taken by every per-plugin table function. */
typedef struct CsPlugin CsPlugin;

/** @brief The versioned function table the server passes to the entry
 *  point; fully defined below. */
typedef struct CsServerApi CsServerApi;

/** @brief Opaque generation-stamped handle to one online player. */
typedef struct CsPlayer CsPlayer;

/** @brief Opaque generation-stamped handle to one loaded world. */
typedef struct CsWorld CsWorld;

/** @brief Opaque generation-stamped handle to one entity. No table
 *  function uses it yet; the handle type is declared so plugins can
 *  store it once entity functions are appended. */
typedef struct CsEntity CsEntity;

/** @brief Opaque handle to the event currently being dispatched, valid
 *  only inside the event callback that received it. */
typedef struct CsEvent CsEvent;

/** @brief Opaque handle to the sender of one command invocation, valid
 *  only inside the command callback that received it. */
typedef struct CsCommandSender CsCommandSender;

/** @brief A double-precision world position. */
typedef struct CsVec3 {
    double x;
    double y;
    double z;
} CsVec3;

/** @brief A counted list of NUL-terminated strings owned by the side
 *  that built the struct; @p items is NULL when @p count is 0 and the
 *  reader never mutates or frees it. */
typedef struct CsStringList {
    const char* const* items;
    uint32_t count;
} CsStringList;

/** @brief Event listener priorities, in the order the server runs them:
 *  LOWEST first, MONITOR last (observation only). */
enum {
    CS_PRIORITY_LOWEST = 0,
    CS_PRIORITY_LOW = 1,
    CS_PRIORITY_NORMAL = 2,
    CS_PRIORITY_HIGH = 3,
    CS_PRIORITY_HIGHEST = 4,
    CS_PRIORITY_MONITOR = 5
};

/** @brief The lifecycle callbacks the plugin fills in its entry point.
 *  Every hook may be NULL: a missing hook behaves like a successful
 *  empty one. Hooks run on the main thread. */
typedef struct CsPluginCallbacks {
    /** @brief sizeof(CsPluginCallbacks) stamped by the plugin. */
    uint32_t size;
    /** @brief Runs once after the entry point returns 1; returning 0
     *  discards the plugin. */
    int (*onLoad)(CsPlugin* plugin);
    /** @brief Runs when the plugin is enabled (after every onLoad);
     *  returning 0 disables and discards the plugin. */
    int (*onEnable)(CsPlugin* plugin);
    /** @brief Runs on disable (/plugins reload, shutdown); undo here
     *  what onEnable did. */
    void (*onDisable)(CsPlugin* plugin);
    /** @brief Opaque plugin-private pointer, never read by the server. */
    void* userData;
} CsPluginCallbacks;

/** @brief Optional static metadata a plugin exports through
 *  cursestone_plugin_info(): read by the loader before any plugin code
 *  runs. Fields carry pointers to static storage owned by the plugin. */
typedef struct CsPluginInfo {
    /** @brief sizeof(CsPluginInfo) stamped by the plugin; the loader
     *  reads a field only when the size covers it. */
    uint32_t size;
    /** @brief Unique plugin name; NULL/"" falls back to the file stem. */
    const char* name;
    /** @brief Plugin version string (may be NULL/""). */
    const char* version;
    /** @brief Plugin author (may be NULL/""). */
    const char* author;
    /** @brief Hard dependencies: must exist and load before this plugin. */
    CsStringList depend;
    /** @brief Soft dependencies: load before this plugin when present. */
    CsStringList softdepend;
    /** @brief Plugins that must load AFTER this one, when they exist. */
    CsStringList loadBefore;
} CsPluginInfo;

/**
 * @brief The versioned function table the server passes to
 *        cursestone_plugin_entry().
 *
 * @p size comes first so a plugin built against an older header never
 * reads past the table it received; @p versionMajor/@p versionMinor
 * carry the server's plugin API version. Every function runs on the
 * main thread and reports an expired handle by returning 0/NULL or
 * writing "" — never by dereferencing freed memory.
 */
struct CsServerApi {
    /** @brief sizeof(CsServerApi) of the server's header set. */
    uint32_t size;
    /** @brief Server plugin API major; a plugin whose required major
     *  differs must return 0 from its entry point. */
    uint32_t versionMajor;
    /** @brief Server plugin API minor; >= the plugin's minor when the
     *  major matches. */
    uint32_t versionMinor;

    /** @brief Writes an informational log line prefixed with the
     *  plugin's name.
     *
     * @param plugin Handle from the entry point.
     * @param message NUL-terminated line, no trailing newline. */
    void (*logInfo)(CsPlugin* plugin, const char* message);
    /** @brief Writes a warning log line prefixed with the plugin's
     *  name.
     *
     * @param plugin Handle from the entry point.
     * @param message NUL-terminated line, no trailing newline. */
    void (*logWarn)(CsPlugin* plugin, const char* message);
    /** @brief Writes an error log line prefixed with the plugin's
     *  name.
     *
     * @param plugin Handle from the entry point.
     * @param message NUL-terminated line, no trailing newline. */
    void (*logError)(CsPlugin* plugin, const char* message);
    /** @brief The plugin's private data folder.
     *
     * @param plugin Handle from the entry point.
     * @return A NUL-terminated path owned by the server, valid until
     *         the plugin is disabled. */
    const char* (*dataFolder)(CsPlugin* plugin);
    /** @brief Sends a chat line to every connected player.
     *
     * @param message NUL-terminated chat line. */
    void (*broadcast)(const char* message);

    /** @brief Finds one online player by exact name.
     *
     * @param plugin Handle from the entry point; owns the returned
     *        handle (it expires when the plugin is disabled).
     * @param name Player name to match.
     * @return A live player handle, or NULL when nobody is online
     *         under that name. */
    CsPlayer* (*findPlayer)(CsPlugin* plugin, const char* name);
    /** @brief The number of currently online players. */
    uint32_t (*playerCount)(void);
    /** @brief Copies up to @p max live player handles into @p out; the
     *  handles are owned by @p plugin and expire when it is disabled.
     *
     * @param plugin Handle from the entry point.
     * @param out Destination array, may be NULL when @p max is 0.
     * @param max Capacity of @p out.
     * @return The number of handles written. */
    uint32_t (*listPlayers)(CsPlugin* plugin, CsPlayer** out, uint32_t max);
    /** @brief Copies the player's name into a caller buffer.
     *
     * @param player Player handle.
     * @param out Destination buffer, may be NULL when @p cap is 0.
     * @param cap Capacity of @p out including the NUL.
     * @return The full name length without the NUL; 0 when the handle
     *         is expired. @p out is NUL-terminated when @p cap > 0. */
    uint32_t (*playerName)(CsPlayer* player, char* out, uint32_t cap);
    /** @brief Sends one chat line to the player; ignored when the
     *  handle is expired.
     *
     * @param player Player handle.
     * @param message NUL-terminated chat line. */
    void (*playerMessage)(CsPlayer* player, const char* message);
    /** @brief Disconnects the player with a reason; ignored when the
     *  handle is expired.
     *
     * @param player Player handle.
     * @param reason NUL-terminated reason shown to the player. */
    void (*playerKick)(CsPlayer* player, const char* reason);
    /** @brief Teleports the player inside their current world.
     *
     * @param player Player handle.
     * @param x,y,z Target position in world coordinates.
     * @return 1 on success, 0 when the handle is expired. */
    int (*playerTeleport)(CsPlayer* player, double x, double y, double z);
    /** @brief Reads the player's current position.
     *
     * @param player Player handle.
     * @param out Destination position, may be NULL.
     * @return 1 and fills @p out on success, 0 when the handle is
     *         expired. */
    int (*playerPosition)(CsPlayer* player, CsVec3* out);
    /** @brief The player's current health.
     *
     * @param player Player handle.
     * @return Current health; 0 when the handle is expired. */
    float (*playerHealth)(CsPlayer* player);
    /** @brief Whether the player has operator status.
     *
     * @param player Player handle.
     * @return 1 for operators, 0 otherwise or when the handle is
     *         expired. */
    int (*playerIsOp)(CsPlayer* player);
    /** @brief Whether the player holds a permission node.
     *
     * @param player Player handle.
     * @param node Permission node to check.
     * @return 1 when granted, 0 otherwise or when the handle is
     *         expired. */
    int (*playerHasPermission)(CsPlayer* player, const char* node);

    /** @brief The default (spawn) world.
     *
     * @param plugin Handle from the entry point; owns the returned
     *        handle (it expires when the plugin is disabled).
     * @return A live world handle, or NULL before boot completes. */
    CsWorld* (*defaultWorld)(CsPlugin* plugin);
    /** @brief Finds one loaded world by name.
     *
     * @param plugin Handle from the entry point; owns the returned
     *        handle (it expires when the plugin is disabled).
     * @param name World name to match.
     * @return A live world handle, or NULL when no world carries that
     *         name. */
    CsWorld* (*findWorld)(CsPlugin* plugin, const char* name);
    /** @brief Copies the world's name into a caller buffer.
     *
     * @param world World handle.
     * @param out Destination buffer, may be NULL when @p cap is 0.
     * @param cap Capacity of @p out including the NUL.
     * @return The full name length without the NUL; 0 when the handle
     *         is expired. @p out is NUL-terminated when @p cap > 0. */
    uint32_t (*worldName)(CsWorld* world, char* out, uint32_t cap);
    /** @brief Reads one block id; unloaded chunks are not generated.
     *
     * @param world World handle.
     * @param x,y,z Block coordinates.
     * @return The block id, or 0 outside loaded chunks or when the
     *         handle is expired. */
    uint8_t (*worldGetBlock)(CsWorld* world, int32_t x, int32_t y, int32_t z);
    /** @brief Writes one block id and metadata value; ignored when the
     *  handle is expired.
     *
     * @param world World handle.
     * @param x,y,z Block coordinates.
     * @param id Block id to write.
     * @param data Block metadata value to write. */
    void (*worldSetBlock)(CsWorld* world, int32_t x, int32_t y, int32_t z, uint8_t id,
                          uint8_t data);

    /** @brief Subscribes one event callback.
     *
     * The accepted type names are the shared event names: "PlayerJoin",
     * "PlayerQuit", "PlayerChat", "BlockBreak", "BlockPlace" and
     * "EntityDamage". The callback runs on the main thread; the
     * CsEvent* it receives expires when the callback returns.
     *
     * @param plugin Handle from the entry point; the subscription is
     *        dropped automatically when the plugin is disabled.
     * @param type One of the accepted event names.
     * @param priority A CS_PRIORITY_* value.
     * @param ignoreCancelled 1 to keep receiving cancelled events.
     * @param callback Function called for every dispatched event.
     * @param userData Opaque pointer passed back to every call.
     * @return The subscription id, or 0 for an unknown type. */
    uint64_t (*subscribeEvent)(CsPlugin* plugin, const char* type, int priority,
                               int ignoreCancelled,
                               void (*callback)(CsEvent* event, void* userData), void* userData);
    /** @brief Cancels the event being dispatched; a no-op for event
     *  types that cannot be cancelled.
     *
     * @param event Handle from the current callback. */
    void (*eventCancel)(CsEvent* event);
    /** @brief Whether the event being dispatched is cancelled.
     *
     * @param event Handle from the current callback.
     * @return 1 when cancelled (always 0 for non-cancellable types). */
    int (*eventIsCancelled)(CsEvent* event);

    /** @brief Registers one chat command in the plugin's name; the
     *  registration is dropped automatically when the plugin is
     *  disabled. Fails when the name is already taken.
     *
     * The callback runs one tick AFTER the invocation, on the main
     * thread; the CsCommandSender* it receives expires when the
     * callback returns. @p args is the argument string after the
     * command name, "" when absent.
     *
     * @param plugin Handle from the entry point.
     * @param name Lowercase command name without the leading slash.
     * @param description One-line description for /help, may be "".
     * @param execute Function called for every invocation.
     * @param userData Opaque pointer passed back to every call.
     * @return 1 when registered, 0 when the name is taken. */
    int (*registerCommand)(CsPlugin* plugin, const char* name, const char* description,
                           void (*execute)(CsCommandSender* sender, const char* args,
                                           void* userData),
                           void* userData);
    /** @brief Replies to the sender of the command being executed:
     *  chat for a player, the server log for the console.
     *
     * @param sender Handle from the current command callback.
     * @param message NUL-terminated reply line. */
    void (*commandReply)(CsCommandSender* sender, const char* message);

    /** @brief Runs the callback once after @p ticks server ticks.
     *
     * @param plugin Handle from the entry point; the task is dropped
     *        automatically when the plugin is disabled.
     * @param ticks Delay in server ticks (at least 1).
     * @param callback Function called on the main thread.
     * @param userData Opaque pointer passed back to the call.
     * @return The task id, or 0 when the plugin handle is invalid. */
    uint64_t (*scheduleLater)(CsPlugin* plugin, uint32_t ticks,
                              void (*callback)(CsPlugin* plugin, void* userData), void* userData);
    /** @brief Runs the callback every @p server ticks until cancelled
     *  or the plugin is disabled.
     *
     * @param plugin Handle from the entry point.
     * @param ticks Period in server ticks (at least 1).
     * @param callback Function called on the main thread each period.
     * @param userData Opaque pointer passed back to every call.
     * @return The task id, or 0 when the plugin handle is invalid. */
    uint64_t (*scheduleEvery)(CsPlugin* plugin, uint32_t ticks,
                              void (*callback)(CsPlugin* plugin, void* userData), void* userData);
    /** @brief Cancels one task scheduled by this plugin; harmless for
     *  an unknown or already finished id.
     *
     * @param plugin Handle from the entry point.
     * @param taskId Id returned by scheduleLater/scheduleEvery. */
    void (*cancelTask)(CsPlugin* plugin, uint64_t taskId);

    /** @brief The held stack's remaining durability.
     *
     * @param player Player handle.
     * @return Max durability minus the accumulated wear, clamped at 0;
     *         -1 when the handle is expired or the held item is not
     *         damageable. */
    int (*playerGetDurability)(CsPlayer* player);
    /** @brief The held item family's maximum durability.
     *
     * @param player Player handle.
     * @return Durability points before the held item breaks; 0 when the
     *         handle is expired or the held item is not damageable. */
    int (*playerGetMaxDurability)(CsPlayer* player);
    /** @brief Sets the held stack's remaining durability.
     *
     * A value above the maximum clamps to it; 0 (or less) breaks the
     * stack through the vanilla break path: the held slot empties and
     * the break sound plays at the player. Ignored when the handle is
     * expired or the held item is not damageable.
     *
     * @param player Player handle.
     * @param durability Remaining durability points to set.
     * @return 1 when the held stack was updated or broken, 0
     *         otherwise. */
    int (*playerSetDurability)(CsPlayer* player, int durability);
};

/**
 * @brief The entry point every C plugin exports.
 *
 * The server calls it once after the library is opened, before any
 * lifecycle hook. The plugin compares @p api->versionMajor against
 * CURSESTONE_C_API_MAJOR and returns 0 on a mismatch; otherwise it
 * fills @p callbacks (including size) and returns 1. Returning 0 makes
 * the server refuse the load with a diagnostic naming both versions.
 *
 * @param api The server's function table.
 * @param plugin Handle identifying this plugin for table functions.
 * @param callbacks Output: the plugin's lifecycle callbacks and user
 *        data.
 * @return 1 when the callbacks were filled, 0 when the server's API
 *         major is not supported.
 */
CURSESTONE_PLUGIN_EXPORT int cursestone_plugin_entry(const CsServerApi* api, CsPlugin* plugin,
                                                     CsPluginCallbacks* callbacks);

/**
 * @brief Optional metadata export the loader reads before calling the
 *        entry point.
 *
 * @return A pointer to plugin-owned static storage, or NULL when the
 *         plugin declares no metadata. The struct's @p size decides
 *         which fields the loader reads.
 */
CURSESTONE_PLUGIN_EXPORT const CsPluginInfo* cursestone_plugin_info(void);

#ifdef __cplusplus
}
#endif
