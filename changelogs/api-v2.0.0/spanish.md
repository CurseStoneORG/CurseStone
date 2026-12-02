# Plugin API 2.0.0 — la C ABI legacy v1 fue eliminada

CurseStone plugin API generación 2.0.0 (`CURSESTONE_API` pasa de 1.0.3 a
2.0.0: major, cambio incompatible).

### Eliminado
- La C ABI legacy v1 para plugins: el header C puro (`NativeAPI.h`, las
  tablas de punteros `CsPluginVTable` / `CsPluginApi`, `CS_PLUGIN_ENTRY` /
  `CurseStonePlugin_entry`), su cargador (`NativePlugin`,
  `NativeCommand`) y el plugin de referencia (`plugins/HelloNative/`,
  el target `cursestone-example-plugin`). No queda shim: una librería
  sin los símbolos de entrada del SDK se rechaza al cargar con el
  diagnóstico accionable 1008 ("this .so is not a CurseStone SDK plugin;
  rebuild it against cursestone::sdk").

### Migración
- Migrar al SDK basado en clases: enlazar `cursestone::sdk`, heredar de
  `cs::Plugin`, sellar con `CS_PLUGIN`. La tabla de migración está en
  `docs/plugin-api/migration.md`; el ejemplo portado es
  `plugins/HelloCpp/`.

### También en esta generación (aditivo, F1..F10)
- El SDK exportado: fachada `cs::Server`, eventos con prioridades, los
  registros register(), hooks de paquetes, servicios entre plugins, Lua
  trusted, validación por hash de ABI, la API completa de clases de
  entidad/items/bloques con fábricas de entidades, y el mirror de
  headers de clases reales `<cursestone/core/...>` para plugins
  externos.

### Motor de entidades genérico (esta rama, cambio incompatible)
- El sistema NPC especializado fue eliminado del core:
  `entity::NpcHuman`, el selector `PlayerFace`/`EntityFace`
  (`isPlayerFace` / `entityFaceType` / `PLAYER_FACE`),
  `World::spawnHuman()`, `World::spawnHumanEntityFace()`, la estructura
  de almacenamiento `NpcRow` y su ruta `encodeNpcRowBlob()` /
  `decodeNpcRowBlob()`. No queda un reemplazo renombrado: las
  responsabilidades se trasladaron a las capas genéricas.
- Los plugins construyen sus propios NPCs: un cuerpo `entity::Human`
  (simple o subclase) entregado a `World::spawnEntityObject(obj,
  wireType, kind, x, y, z, yaw, pitch)` — la ÚNICA ruta de creación
  genérica, con yaw/pitch iniciales (por defecto 0.0f, persistidos). El
  `EntityWireKind` del registro elige la cara de red (`HumanNpc` = el
  burst de player-list del protocolo 84, el único canal que muestra una
  skin personalizada; `Mob` = un `AddEntityPacket` simple cuyo modelo es
  `wireType`).
- La persistencia es una fila genérica de entidad
  (`MobChunkCodec::PersistedMob`); la ruta exclusiva de NPCs desapareció.
  Las filas llevan los campos de objeto como tags opcionales y las filas
  vanilla mantienen su salida byte a byte. Las filas NPC experimentales
  pre-genéricas (`id="npc"`) ya no se decodifican: el sistema NPC
  especializado fue trabajo interno del Dev Team, nunca una
  funcionalidad publicada, así que sus filas de esa era no necesitan
  lector de compatibilidad — se descartan al cargar y el roster se
  reescribe sin ellas en el siguiente guardado.
- CORREGIDO: las skins personalizadas que se convertían en
  `Standard_Custom` tras recargar un chunk o reiniciar. Los datos de
  skin son RGBA binarios con bytes 0x00, que el viejo viaje
  `TAG_String` truncaba en el primer nulo; el codec ahora escribe
  `SkinData` como `TAG_BYTE_ARRAY` (bytes exactos, tamaño exacto) y
  lee el canal string legacy, dejando que la verificación de tamaño de
  la restauración decida su destino.
- NUEVO: `Player::getPlayerSkin()` — un `PlayerSkinView`
  (`std::string_view` id + data sobre el almacenamiento del propio
  player, sin copias, duración documentada). Los getters legacy
  `skinId()` / `skinData()` se conservan.
- Lua (BREAKING): se eliminaron los bindings
  `world.spawnHuman` / `world.spawnHumanEntityFace`; Lua conserva la
  superficie genérica de entidades (`spawnEntity`, `entityObject`,
  `get/setEntitySkin`, `setEntityNameTag`, `setEntityNoAi`,
  `moveEntity`, `removeEntity`). Las implementaciones de NPCs humanos
  son una capacidad del SDK (C++).
- El ejemplo del SDK portable `NpcEntityFace.cpp` fue reemplazado por
  `PluginNpc.cpp` (ambas caras de red sobre las APIs genéricas + reuso
  de skin).
- E1010: el hash de ABI se movió (headers públicos cambiaron); los
  plugins compilados con el SDK anterior se recompilan contra el nuevo.
