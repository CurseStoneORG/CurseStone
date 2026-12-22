/*
 _____                     _____ _
/  __ \                   /  ___| |
| |   | | | '__/ __|/ _ \`--. \ __/ _ \| '_ \ / _ \
| \__/\ |_| | |  \__ \  __/\__/ / || (_) | | | |  __/
 \____/\__,_|_|  |___/\___\____/ \__\___/|_| |_|\___/

 * CurseStone | Open Source server Software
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
// The glue source. Layout mirrors the Lua surface one to one: the
// globals (log/server/player/scheduler/plugin/data/commands/registries/
// events/sounds/effects) become static-method classes, the handle
// classes (cs.World/cs.Player/cs.Entity) become objects that carry the
// world/player NAME or the entity handle id and re-resolve on every
// call — stale handles answer null/false, never crash.
#include "plugin/backends/php/PhpGlue.h"

namespace cursestone::plugin {

const char* PhpGlue::source() {
    static const char* kSource = R"PHP(<?php
namespace CurseStone;

// The lifecycle base every PHP plugin's main class extends.
class PluginBase {
    public string $name;
    public string $version;
    public string $author;
    public string $api;
    public string $dataFolder;
    public string $resourcesFolder;

    public function __construct() {
        $m = \cs_plugin_meta();
        $this->name = $m['name'];
        $this->version = $m['version'];
        $this->author = $m['author'];
        $this->api = $m['api'];
        $this->dataFolder = $m['dataFolder'];
        $this->resourcesFolder = $m['resourcesFolder'];
    }

    public function onEnable(): void {}

    public function onDisable(): void {}

    /** Reads a bundled resource file (binary-safe). */
    public function getResource(string $name): ?string {
        $p = \cs_plugin_resource_path($name);
        return $p === null ? null : \file_get_contents($p);
    }

    /** Installs a bundled resource into the plugin's data folder. */
    public function saveResource(string $name, bool $replace = false): bool {
        $src = \cs_plugin_resource_path($name);
        if ($src === null)
            return false;
        $dst = $this->dataFolder . '/' . $name;
        if (\file_exists($dst) && !$replace)
            return false;
        $dir = \dirname($dst);
        if (!\is_dir($dir) && !\mkdir($dir, 0777, true) && !\is_dir($dir))
            return false;
        return \copy($src, $dst);
    }

    /** Relative paths of every bundled resource (recursive). */
    public function listResources(): array {
        $root = $this->resourcesFolder;
        $out = [];
        if (!\is_dir($root))
            return $out;
        $it = new \RecursiveIteratorIterator(
            new \RecursiveDirectoryIterator($root, \FilesystemIterator::SKIP_DOTS));
        foreach ($it as $file) {
            if ($file->isFile())
                $out[] = \str_replace('\\', '/', \substr($file->getPathname(), \strlen($root) + 1));
        }
        \sort($out);
        return $out;
    }

    /** Includes a plugin-relative PHP file once (PHP's load cache). */
    public function include(string $rel): mixed {
        return include_once \cs_plugin_path($rel);
    }
}

final class Log {
    public static function info(string $message): void { \cs_log_info($message); }
    public static function warn(string $message): void { \cs_log_warn($message); }
    public static function error(string $message): void { \cs_log_error($message); }
}

final class Server {
    public static function broadcast(string $message): void { \cs_server_broadcast($message); }
    /** @return string[] online player names */
    public static function players(): array { return \cs_server_players(); }
    public static function getPlayer(string $name): ?Player {
        $n = \cs_server_getplayer($name);
        return $n === null ? null : new Player($n);
    }
    /** @return string[] loaded world names */
    public static function worlds(): array { return \cs_server_worlds(); }
    public static function getWorld(string $name): ?World {
        $n = \cs_server_getworld($name);
        return $n === null ? null : new World($n);
    }
    public static function defaultWorld(): ?World {
        $n = \cs_server_defaultworld();
        return $n === null ? null : new World($n);
    }
    public static function loadWorld(string $name, string $generator = 'normal', int $seed = 0): ?World {
        $n = \cs_server_loadworld($name, $generator, $seed);
        return $n === null ? null : new World($n);
    }
    public static function unloadWorld(string $name): bool { return \cs_server_unloadworld($name); }
    public static function isWorldLoaded(string $name): bool { return \cs_server_isworldloaded($name); }
    public static function ip(): string { return \cs_server_ip(); }
    public static function port(): int { return \cs_server_port(); }
    public static function motd(): string { return \cs_server_motd(); }
    public static function maxPlayers(): int { return \cs_server_maxplayers(); }
    public static function tps(): int { return \cs_server_tps(); }
    public static function mspt(): float { return \cs_server_mspt(); }
    public static function currentTick(): int { return \cs_server_currenttick(); }
    public static function dispatchCommand(string $line): bool { return \cs_server_dispatch($line); }
    public static function broadcastTip(string $message): void { \cs_server_broadcasttip($message); }
    public static function broadcastPopup(string $message): void { \cs_server_broadcastpopup($message); }
    public static function shutdown(): void { \cs_server_shutdown(); }
    public static function getDifficulty(): int { return \cs_server_getdifficulty(); }
    public static function setDifficulty(int $difficulty): void { \cs_server_setdifficulty($difficulty); }
    public static function getDefaultGamemode(): int { return \cs_server_getdefaultgamemode(); }
    /** @return array<int, array{name:string,author:string,version:string,kind:string,enabled:bool}> */
    public static function plugins(): array { return \cs_server_plugins(); }
}

// The name-keyed player surface (every call resolves the live player
// from the string argument).
final class PlayerApi {
    public static function message(string $name, string $message): bool { return \cs_player_message($name, $message); }
    public static function tip(string $name, string $message): bool { return \cs_player_tip($name, $message); }
    public static function popup(string $name, string $message): bool { return \cs_player_popup($name, $message); }
    public static function kick(string $name, string $reason = 'Expulsado'): bool { return \cs_player_kick($name, $reason); }
    public static function teleport(string $name, float $x, float $y, float $z): bool { return \cs_player_teleport($name, $x, $y, $z); }
    public static function teleportWorld(string $name, string $world, float $x, float $y, float $z): bool { return \cs_player_teleportWorld($name, $world, $x, $y, $z); }
    public static function getWorld(string $name): ?World {
        $n = \cs_player_getWorld($name);
        return $n === null ? null : new World($n);
    }
    public static function isOp(string $name): bool { return \cs_player_isOp($name); }
    public static function getHealth(string $name): float { return \cs_player_getHealth($name); }
    public static function setHealth(string $name, int $hp): void { \cs_player_setHealth($name, $hp); }
    public static function setPermission(string $name, string $node, bool $value): bool { return \cs_player_setPermission($name, $node, $value); }
    public static function hasPermission(string $name, string $node): bool { return \cs_player_hasPermission($name, $node); }
    public static function giveItem(string $name, int $id, int $count = 1, int $meta = 0, ?string $customName = null): bool { return \cs_player_giveItem($name, $id, $count, $meta, $customName); }
    /** @return array{id:int,meta:int,count:int,customName:string}|null */
    public static function getHeldItem(string $name): ?array { return \cs_player_gethelditem($name); }
    /** @return int Remaining durability of the held stack (clamped at 0), -1 when the player is offline or holds nothing damageable. */
    public static function getDurability(string $name): int { return \cs_player_getdurability($name); }
    /** @return int The held item family's durability limit, 0 when it never wears or the player is offline. */
    public static function getMaxDurability(string $name): int { return \cs_player_getmaxdurability($name); }
    /** @return bool True when the held stack was updated; 0 (or less) breaks it. */
    public static function setDurability(string $name, int $durability): bool { return \cs_player_setdurability($name, $durability); }
    public static function setNameTag(string $name, string $tag): bool { return \cs_player_setNameTag($name, $tag); }
    public static function getNameTag(string $name): ?string { return \cs_player_getNameTag($name); }
    public static function setDisplayName(string $name, string $dn): bool { return \cs_player_setDisplayName($name, $dn); }
    public static function getDisplayName(string $name): ?string { return \cs_player_getDisplayName($name); }
    /** @return array{x:float,y:float,z:float}|null */
    public static function getPosition(string $name): ?array { return \cs_player_getPosition($name); }
    /** @return array{yaw:float,pitch:float}|null */
    public static function getRotation(string $name): ?array { return \cs_player_getRotation($name); }
    public static function setRotation(string $name, float $yaw, float $pitch): bool { return \cs_player_setRotation($name, $yaw, $pitch); }
    public static function setMotion(string $name, float $x, float $y, float $z): bool { return \cs_player_setMotion($name, $x, $y, $z); }
    public static function playSound(string $name, string $sound, float $x, float $y, float $z, float $pitch = 0.0): bool { return \cs_player_playSound($name, $sound, $x, $y, $z, $pitch); }
    public static function kill(string $name): bool { return \cs_player_kill($name); }
    /** @return array{id:string,data:string}|null */
    public static function getSkin(string $name): ?array { return \cs_player_getSkin($name); }
    public static function getAddress(string $name): ?string { return \cs_player_getaddress($name); }
    public static function getPort(string $name): ?int { return \cs_player_getport($name); }
    public static function getPing(string $name): ?int { return \cs_player_getping($name); }
    public static function getUniqueId(string $name): ?string { return \cs_player_getuniqueid($name); }
    public static function getGamemode(string $name): ?int { return \cs_player_getgamemode($name); }
    public static function setGamemode(string $name, int $gm): bool { return \cs_player_setgamemode($name, $gm); }
    public static function addEffect(string $name, int $id, int $ticks, int $amplifier = 0): bool { return \cs_player_addEffect($name, $id, $ticks, $amplifier); }
    public static function removeEffect(string $name, int $id): bool { return \cs_player_removeEffect($name, $id); }
    public static function hasEffect(string $name, int $id): bool { return \cs_player_hasEffect($name, $id); }
    public static function getEffect(string $name, int $id): ?array { return \cs_player_getEffect($name, $id); }
    public static function getEffects(string $name): ?array { return \cs_player_getEffects($name); }
    public static function clearEffects(string $name): bool { return \cs_player_clearEffects($name); }
}

final class Scheduler {
    public static function later(int $ticks, callable $fn): int { return \cs_scheduler_later($ticks, $fn); }
    public static function every(int $ticks, callable $fn): int { return \cs_scheduler_every($ticks, $fn); }
    public static function cancel(int $taskId): void { \cs_scheduler_cancel($taskId); }
}

final class Plugin {
    public static function include(string $rel): mixed { return include_once \cs_plugin_path($rel); }
    /** @return array{name:string,version:string,author:string,api:string,dataFolder:string,resourcesFolder:string} */
    public static function meta(): array { return \cs_plugin_meta(); }
    public static function getResource(string $name): ?string {
        $p = \cs_plugin_resource_path($name);
        return $p === null ? null : \file_get_contents($p);
    }
    public static function saveResource(string $name, bool $replace = false): bool {
        $src = \cs_plugin_resource_path($name);
        if ($src === null)
            return false;
        $dst = \cs_plugin_meta()['dataFolder'] . '/' . $name;
        if (\file_exists($dst) && !$replace)
            return false;
        $dir = \dirname($dst);
        if (!\is_dir($dir) && !\mkdir($dir, 0777, true) && !\is_dir($dir))
            return false;
        return \copy($src, $dst);
    }
    public static function listResources(): array {
        $root = \cs_plugin_meta()['resourcesFolder'];
        $out = [];
        if (!\is_dir($root))
            return $out;
        $it = new \RecursiveIteratorIterator(
            new \RecursiveDirectoryIterator($root, \FilesystemIterator::SKIP_DOTS));
        foreach ($it as $file) {
            if ($file->isFile())
                $out[] = \str_replace('\\', '/', \substr($file->getPathname(), \strlen($root) + 1));
        }
        \sort($out);
        return $out;
    }
}

final class Data {
    public static function read(string $file): ?string { return \cs_data_read($file); }
    public static function write(string $file, string $content): bool { return \cs_data_write($file, $content); }
    public static function exists(string $file): bool { return \cs_data_exists($file); }
    public static function delete(string $file): bool { return \cs_data_delete($file); }
    /** @return string[] */
    public static function list(): array { return \cs_data_list(); }
    public static function loadYml(string $file): mixed { return \cs_data_loadYml($file); }
    public static function saveYml(string $file, mixed $value): bool { return \cs_data_saveYml($file, $value); }
    public static function loadJson(string $file): mixed {
        $raw = \cs_data_read($file);
        return $raw === null ? null : \json_decode($raw, true);
    }
    public static function saveJson(string $file, mixed $value): bool {
        $json = \json_encode($value, \JSON_PRETTY_PRINT | JSON_UNESCAPED_UNICODE);
        return $json === false ? false : \cs_data_write($file, $json);
    }
}

final class Commands {
    /**
     * @param array{description?:string,usage?:string,permission?:string,override?:bool} $opts
     */
    public static function register(string $name, callable $fn, array $opts = []): bool {
        return \cs_commands_register(\strtolower($name), $opts, $fn);
    }
    public static function registerAlias(string $alias, string $target): bool { return \cs_commands_registerAlias($alias, $target); }
    public static function unregisterAlias(string $alias): bool { return \cs_commands_unregisterAlias($alias); }
    /** @param array{name:string,isConsole:bool,isOp:bool} $sender */
    public static function reply(array $sender, string $message): void { \cs_commands_reply($sender, $message); }
}

final class Registries {
    /** @param string[] $aliases */
    public static function registerEntity(int $id, string $name, array $aliases = [], float $maxHealth = 20.0): bool { return \cs_registries_registerEntity($id, $name, $aliases, $maxHealth); }
    public static function registerItem(int $id): bool { return \cs_registries_registerItem($id); }
    public static function registerEffect(int $id, string $name): bool { return \cs_registries_registerEffect($id, $name); }
    public static function enablePacketHooks(): bool { return \cs_registries_enablePacketHooks(); }
}

final class Effects {
    /** @return array<int, array{id:int,name:string,color:int,bad:bool,instant:bool,custom:bool}> */
    public static function list(): array { return \cs_effects_list(); }
    public static function get(int $id): ?array { return \cs_effects_get($id); }
}

final class Sounds {
    /** @return array<int, array{id:int,name:string}> */
    public static function list(): array { return \cs_sounds_list(); }
}

// The event object handlers receive: dynamic fields per event type plus
// cancel() for the cancellable ones.
#[\AllowDynamicProperties]
class Event {
    public bool $cancelled = false;
    public function cancel(): void { $this->cancelled = true; }
}

final class Events {
    /** DamageCause constants (stamped by the server at engine start). */
    public static array $CAUSE = [];

    public static function on(string $type, callable $handler, ?string $priority = null, bool $ignoreCancelled = false): void {
        \cs_events_on($type, $handler, $priority, $ignoreCancelled);
    }
    public static function fire(string $name, mixed $data = []): void { \cs_events_fire($name, $data); }
    public static function cause(string $name): ?int { return self::$CAUSE[$name] ?? null; }
}

final class World {
    public function __construct(public readonly string $name) {}
    public function seed(): ?int { return \cs_world_seed($this->name); }
    public function dimension(): ?int { return \cs_world_dimension($this->name); }
    public function getTime(): ?int { return \cs_world_gettime($this->name); }
    public function setTime(int $t): bool { return \cs_world_settime($this->name, $t); }
    public function getBlock(int $x, int $y, int $z): ?int { return \cs_world_getblock($this->name, $x, $y, $z); }
    public function getBlockMeta(int $x, int $y, int $z): ?int { return \cs_world_getblockmeta($this->name, $x, $y, $z); }
    public function setBlock(int $x, int $y, int $z, int $id, int $meta = 0): bool { return \cs_world_setblock($this->name, $x, $y, $z, $id, $meta); }
    public function fill(int $x1, int $y1, int $z1, int $x2, int $y2, int $z2, int $id, int $meta = 0): ?int { return \cs_world_fill($this->name, $x1, $y1, $z1, $x2, $y2, $z2, $id, $meta); }
    /** @param int[] $cells flat x,y,z,id,meta,.. */
    public function setBlocks(array $cells): ?int { return \cs_world_setblocks($this->name, $cells); }
    /** @return int[]|null flat id,meta,.. in the fill write order */
    public function getBlocks(int $x1, int $y1, int $z1, int $x2, int $y2, int $z2): ?array { return \cs_world_getblocks($this->name, $x1, $y1, $z1, $x2, $y2, $z2); }
    /** @return array{x:float,y:float,z:float}|null */
    public function getSpawn(): ?array { return \cs_world_getspawn($this->name); }
    public function setSpawn(float $x, float $y, float $z): bool { return \cs_world_setspawn($this->name, $x, $y, $z); }
    /** @return string[] */
    public function getPlayers(): ?array { return \cs_world_getplayers($this->name); }
    public function playerCount(): ?int { return \cs_world_playercount($this->name); }
    public function isChunkLoaded(int $cx, int $cz): ?bool { return \cs_world_ischunkloaded($this->name, $cx, $cz); }
    public function chunkCount(): ?int { return \cs_world_chunkcount($this->name); }
    public function generator(): ?string { return \cs_world_generator($this->name); }
    public function isDefault(): ?bool { return \cs_world_isdefault($this->name); }
    public function save(): ?bool { return \cs_world_save($this->name); }
    public function unload(): ?bool { return \cs_world_unload($this->name); }
    public function spawnParticle(float $x, float $y, float $z, string|int $type, int $data = 0): bool { return \cs_world_spawnparticle($this->name, $x, $y, $z, $type, $data); }
    public function spawnBlockParticles(int $x, int $y, int $z, int $id, int $meta = 0): bool { return \cs_world_spawnblockparticles($this->name, $x, $y, $z, $id, $meta); }
    public function spawnSplashParticles(float $x, float $y, float $z, int $rgb): bool { return \cs_world_splashparticles($this->name, $x, $y, $z, $rgb); }
    public function playSound(float $x, float $y, float $z, string $sound, float $pitch = 0.0): bool { return \cs_world_playsound($this->name, $x, $y, $z, $sound, $pitch); }
    public function levelEvent(int $eventId, float $x, float $y, float $z, int $data = 0): bool { return \cs_world_levelevent($this->name, $eventId, $x, $y, $z, $data); }
    public function spawnFloatingText(float $x, float $y, float $z, string $text, int $ttl = 0): ?int { return \cs_world_spawnfloatingtext($this->name, $x, $y, $z, $text, $ttl); }
    public function moveFloatingText(int $id, float $x, float $y, float $z): ?bool { return \cs_world_movefloatingtext($this->name, $id, $x, $y, $z); }
    public function setFloatingText(int $id, string $text): ?bool { return \cs_world_setfloatingtext($this->name, $id, $text); }
    public function setFloatingTextTitle(int $id, string $title): ?bool { return \cs_world_setfloatingtexttitle($this->name, $id, $title); }
    public function setFloatingTextBody(int $id, string $body): ?bool { return \cs_world_setfloatingtextbody($this->name, $id, $body); }
    public function setFloatingTextVisible(int $id, bool $visible): ?bool { return \cs_world_setfloatingtextvisible($this->name, $id, $visible); }
    public function setFloatingTextFollow(int $id, int $eid): ?bool { return \cs_world_setfloatingtextfollow($this->name, $id, $eid); }
    public function setFloatingTextFollowPlayer(int $id, string $name): ?bool { return \cs_world_setfloatingtextfollowplayer($this->name, $id, $name); }
    /** @param string[]|null $viewers null restores "everyone" */
    public function setFloatingTextViewers(int $id, ?array $viewers): ?bool { return \cs_world_setfloatingtextviewers($this->name, $id, $viewers ?? []); }
    /** @return array<int, array{id:int,x:float,y:float,z:float,text:string,title:string,body:string,visible:bool,follow:int}>|null */
    public function getFloatingTexts(): ?array { return \cs_world_getfloatingtexts($this->name); }
    public function removeFloatingText(int $id): ?bool { return \cs_world_removefloatingtext($this->name, $id); }
    public function spawnEntity(string|int $type, float $x, float $y, float $z, float $yaw = 0.0, float $pitch = 0.0): ?int { return \cs_world_spawnentity($this->name, $type, $x, $y, $z, $yaw, $pitch); }
    public function moveEntity(int $id, float $x, float $y, float $z, float $yaw = -9999.0, float $pitch = -9999.0): ?bool { return \cs_world_moveentity($this->name, $id, $x, $y, $z, $yaw, $pitch); }
    public function removeEntity(int $id): ?bool { return \cs_world_removeentity($this->name, $id); }
    /** @return array{id:int,type:int,name:string,x:float,y:float,z:float,yaw:float,pitch:float}|null */
    public function getEntity(int $id): ?array { return \cs_world_getentity($this->name, $id); }
    public function getEntities(): ?array { return \cs_world_getentities($this->name); }
    /** @return array<string, int> */
    public function entityTypes(): ?array { return \cs_world_entitytypes($this->name); }
    public function setEntityNameTag(int $eid, string $tag): ?bool { return \cs_world_setentitynametag($this->name, $eid, $tag); }
    public function getEntityNameTag(int $eid): ?string { return \cs_world_getentitynametag($this->name, $eid); }
    /** @return array{id:string,data:string}|null */
    public function getEntitySkin(int $eid): ?array { return \cs_world_getentityskin($this->name, $eid); }
    public function setEntitySkin(int $eid, string $skinId, string $skinData): ?bool { return \cs_world_setentityskin($this->name, $eid, $skinId, $skinData); }
    public function lookAt(int $eid, float $x, float $y, float $z): ?bool { return \cs_world_lookat($this->name, $eid, $x, $y, $z); }
    public function setEntityNoAi(int $eid, bool $noAi): ?bool { return \cs_world_setentitynoai($this->name, $eid, $noAi); }
    public function getEntityNoAi(int $eid): ?bool { return \cs_world_getentitynoai($this->name, $eid); }
    public function spawnEntityTo(int $eid, string $name): ?bool { return \cs_world_spawnentityto($this->name, $eid, $name); }
    public function despawnEntityFrom(int $eid, string $name): ?bool { return \cs_world_despawnentityfrom($this->name, $eid, $name); }
    public function afterTicks(int $ticks, callable $fn): ?int { return \cs_world_afterticks($this->name, $ticks, $fn); }
    /** Entity object for an entity id (null when it has no body). */
    public function entityObject(int $eid): ?Entity {
        $h = \cs_world_entityobject($this->name, $eid);
        return $h === null ? null : new Entity($h);
    }
    public function getEntityHealth(int $id): ?float { return \cs_world_getentityhealth($this->name, $id); }
    public function getEntityMaxHealth(int $id): ?float { return \cs_world_getentitymaxhealth($this->name, $id); }
    public function setEntityHealth(int $id, float $hp): ?bool { return \cs_world_setentityhealth($this->name, $id, $hp); }
    public function setEntityMaxHealth(int $id, float $max): ?bool { return \cs_world_setentitymaxhealth($this->name, $id, $max); }
    /** @return "hurt"|"killed"|"cancelled"|null */
    public function damageEntity(int $id, float $amount, string|int $cause = 0): ?string { return \cs_world_damageentity($this->name, $id, $amount, $cause); }
    public function createExplosion(float $x, float $y, float $z, float $power, bool $breaks = true): ?int { return \cs_world_createexplosion($this->name, $x, $y, $z, $power, $breaks); }
    public function spawnPrimedTnt(float $x, float $y, float $z, int $fuse = 80, float $vx = 0.0, float $vy = 0.0, float $vz = 0.0): ?int { return \cs_world_spawnprimedtnt($this->name, $x, $y, $z, $fuse, $vx, $vy, $vz); }
    public function addEntityEffect(int $eid, int $id, int $ticks, int $amplifier = 0): ?bool { return \cs_world_addentityeffect($this->name, $eid, $id, $ticks, $amplifier); }
    public function removeEntityEffect(int $eid, int $id): ?bool { return \cs_world_removeentityeffect($this->name, $eid, $id); }
    public function hasEntityEffect(int $eid, int $id): ?bool { return \cs_world_hasentityeffect($this->name, $eid, $id); }
    public function getEntityEffect(int $eid, int $id): ?array { return \cs_world_getentityeffect($this->name, $eid, $id); }
    public function getEntityEffects(int $eid): ?array { return \cs_world_getentityeffects($this->name, $eid); }
    public function clearEntityEffects(int $eid): ?bool { return \cs_world_clearentityeffects($this->name, $eid); }
}

final class Player {
    public function __construct(public readonly string $name) {}
    public function getName(): string { return $this->name; }
    public function isOnline(): bool { return \cs_player_online($this->name); }
    public function message(string $m): bool { return \cs_player_message($this->name, $m); }
    public function sendMessage(string $m): bool { return \cs_player_message($this->name, $m); }
    public function tip(string $m): bool { return \cs_player_tip($this->name, $m); }
    public function sendTip(string $m): bool { return \cs_player_tip($this->name, $m); }
    public function popup(string $m): bool { return \cs_player_popup($this->name, $m); }
    public function sendPopup(string $m): bool { return \cs_player_popup($this->name, $m); }
    public function kick(string $reason = 'Expulsado'): bool { return \cs_player_kick($this->name, $reason); }
    public function teleport(float $x, float $y, float $z): bool { return \cs_player_teleport($this->name, $x, $y, $z); }
    public function teleportWorld(string $world, float $x, float $y, float $z): bool { return \cs_player_teleportWorld($this->name, $world, $x, $y, $z); }
    public function getWorld(): ?World {
        $n = \cs_player_getWorld($this->name);
        return $n === null ? null : new World($n);
    }
    public function isOp(): bool { return \cs_player_isOp($this->name); }
    public function getHealth(): float { return \cs_player_getHealth($this->name); }
    public function setHealth(int $hp): void { \cs_player_setHealth($this->name, $hp); }
    public function setPermission(string $node, bool $value): bool { return \cs_player_setPermission($this->name, $node, $value); }
    public function hasPermission(string $node): bool { return \cs_player_hasPermission($this->name, $node); }
    public function giveItem(int $id, int $count = 1, int $meta = 0, ?string $customName = null): bool { return \cs_player_giveItem($this->name, $id, $count, $meta, $customName); }
    public function getHeldItem(): ?array { return \cs_player_gethelditem($this->name); }
    /** @return int Remaining durability of the held stack (clamped at 0), -1 when the player is offline or holds nothing damageable. */
    public function getDurability(): int { return \cs_player_getdurability($this->name); }
    /** @return int The held item family's durability limit, 0 when it never wears or the player is offline. */
    public function getMaxDurability(): int { return \cs_player_getmaxdurability($this->name); }
    /** @return bool True when the held stack was updated; 0 (or less) breaks it. */
    public function setDurability(int $durability): bool { return \cs_player_setdurability($this->name, $durability); }
    public function setNameTag(string $tag): bool { return \cs_player_setNameTag($this->name, $tag); }
    public function getNameTag(): ?string { return \cs_player_getNameTag($this->name); }
    public function setDisplayName(string $dn): bool { return \cs_player_setDisplayName($this->name, $dn); }
    public function getDisplayName(): ?string { return \cs_player_getDisplayName($this->name); }
    public function getPosition(): ?array { return \cs_player_getPosition($this->name); }
    public function getRotation(): ?array { return \cs_player_getRotation($this->name); }
    public function setRotation(float $yaw, float $pitch): bool { return \cs_player_setRotation($this->name, $yaw, $pitch); }
    public function setMotion(float $x, float $y, float $z): bool { return \cs_player_setMotion($this->name, $x, $y, $z); }
    public function playSound(string $sound, float $x, float $y, float $z, float $pitch = 0.0): bool { return \cs_player_playSound($this->name, $sound, $x, $y, $z, $pitch); }
    public function kill(): bool { return \cs_player_kill($this->name); }
    public function getSkin(): ?array { return \cs_player_getSkin($this->name); }
    public function getAddress(): ?string { return \cs_player_getaddress($this->name); }
    public function getPort(): ?int { return \cs_player_getport($this->name); }
    public function getPing(): ?int { return \cs_player_getping($this->name); }
    public function getUniqueId(): ?string { return \cs_player_getuniqueid($this->name); }
    public function getGamemode(): ?int { return \cs_player_getgamemode($this->name); }
    public function setGamemode(int $gm): bool { return \cs_player_setgamemode($this->name, $gm); }
    public function addEffect(int $id, int $ticks, int $amplifier = 0): bool { return \cs_player_addEffect($this->name, $id, $ticks, $amplifier); }
    public function removeEffect(int $id): bool { return \cs_player_removeEffect($this->name, $id); }
    public function hasEffect(int $id): bool { return \cs_player_hasEffect($this->name, $id); }
    public function getEffect(int $id): ?array { return \cs_player_getEffect($this->name, $id); }
    public function getEffects(): ?array { return \cs_player_getEffects($this->name); }
    public function clearEffects(): bool { return \cs_player_clearEffects($this->name); }
}

final class Entity {
    public function __construct(public readonly int $handle) {}
    public function runtimeId(): ?int { return \cs_entity_runtimeid($this->handle); }
    public function nameTag(): ?string { return \cs_entity_nametag($this->handle); }
}
)PHP";
    return kSource;
}

} // namespace cursestone::plugin
