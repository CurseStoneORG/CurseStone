# CurseStone API v2.0.1 Release

Cambios desde la versión v2.0.0.

### Añadido
- La consola remota Source RCON: un listener TCP que habla el protocolo Source RCON — paquetes enmarcados por longitud, una autenticación por contraseña respondida con una respuesta de autenticación y comparada en tiempo constante, manejo de exec-command despachado en el hilo principal a través del scheduler síncrono con la salida del comando capturada para la respuesta, un timeout de recepción que suelta a los pares silenciosos tras una ventana de inactividad, y un tope de sesiones concurrentes.
- Las opciones `rcon.enabled`, `rcon.port` y `rcon.password` en `server.properties` (las claves faltantes se añaden a los archivos existentes en la pasada de completado): la consola arranca solo si está activada con una contraseña establecida — una contraseña vacía la mantiene apagada con un aviso, un puerto fuera de rango avisa y la omite, y un fallo de bind desactiva la consola en lugar de abortar el arranque.
- La API de efectos para plugins: el catálogo `cs::effects` con una fábrica de efectos validada en el SDK de C++, y la superficie `effects` de Lua con el catálogo (`effects.list`, `effects.get`) más control de efectos sobre jugadores y entidades — `player.addEffect`/`removeEffect`/`hasEffect`/`getEffect`/`getEffects`/`clearEffects` y las filas equivalentes `world:addEntityEffect`/`removeEntityEffect`/`hasEntityEffect`/`getEntityEffect`/`getEntityEffects`/`clearEntityEffects`, respaldadas por la eliminación de efectos de mobs y las consultas de instantáneas en `World`.
- Los eventos de efectos: `EntityEffectEvent` expuesto a Lua como el evento cancelable `EntityEffect`, `EntityEffectRemoveEvent` al eliminar, los eventos disparándose también para los mobs del mundo, y el resultado de `Living::addEffect`/`World::addMobEffect` reportado al llamador.
- La búsqueda de skin de jugador en la API de plugins: `cs::Server::getSkin(name)` copia el par de skin del jugador activo como un valor que sobrevive a la llamada, y `player.getSkin` devuelve `{ id, data }` con el blob RGBA byte-exacto dentro de una cadena de Lua (nil cuando el nombre no está en línea).
- Identidad y latencia del jugador en la API de plugins: `getPing()` lee el RTT de la sesión a través de un canal de publicación sin carreras y responde 0 hasta el primer pong de keepalive, `getUniqueId()` entrega el UUID de login, `player.getAddress`/`getPort`/`getPing`/`getUniqueId` exponen el bloque de identidad desde Lua (nil para un nombre fuera de línea), y el handle que devuelve `server.getPlayer()` lleva `address`, `port`, `ping` y `uniqueId` sobre los mismos datos de login.
- Información del servidor en la API de plugins: la fachada `cs::Server` gana `getIp()`/`getPort()` junto a los accesores de MOTD/jugadores máximos más `broadcastTip()`/`broadcastPopup()` sobre la instantánea thread-safe de jugadores, y la tabla `server` de Lua expone `ip`, `port`, `motd`, `maxPlayers`, `tps`, `mspt` y `currentTick`.
- Control de consola desde plugins: `server.dispatchCommand` ejecuta un comando a través del mapa de comandos real en el hilo principal; `server.shutdown()` usa la ruta diferida que usa el comando `/stop`, así un plugin puede llamarlo a mitad de tick; `server.getDifficulty`/`setDifficulty` (el cambio acota el valor y empuja un SetDifficultyPacket a cada cliente conectado) y `server.getDefaultGamemode` completan la superficie de control, y `server.plugins` lista los plugins cargados (nombre, autor, versión, tipo, activado).
- El cambio de modo de juego desde plugins: `player.getGamemode`/`player.setGamemode` envuelven el cambio de modo de juego interno y disparan el `PlayerGamemodeChangeEvent` cancelable exactamente como el comando `/gamemode`.
- Tip, popup y kick en el handle de jugador: los handles de `server.getPlayer()` alcanzan la misma superficie de control `tip`/`popup`/`kick` que tiene la API de Lua por nombre.

### Corregido
- Las skins de jugadores guardaban una etiqueta `Skin/Data` vacía en cada guardado: el blob es RGBA binario que suele empezar en un píxel transparente, así que copiarlo por la ruta de cadena terminada en NUL lo cortaba en el primer byte 0x00; la ruta de guardado ahora lleva los bytes exactos mediante el constructor de etiqueta por longitud.
- Las skins de entidades se truncaban igual a través de los bindings de Lua (`getEntitySkin`/`setEntitySkin` cortaban el dato RGBA en su primer byte 0x00); ambos lados ahora empujan y leen el valor con su longitud explícita.
- La superficie de efectos de Lua fallaba al enlazar en algunas plataformas (el símbolo del puente de mundo estaba declarado fuera de su namespace de definición).

### Notas
- Comparado contra la v2.0.0.
- Un solo sistema de versiones: la versión de release de CurseStone es la versión de la API de plugins — CurseStone API 2.0.1. Los plugins compilados contra los headers 2.0.0 se rechazan al cargar hasta recompilarlos contra el SDK 2.0.1.
- La consola remota es opcional: permanece apagada hasta poner `rcon.enabled=true` con una `rcon.password` no vacía en `server.properties`.
- Cliente objetivo: Minecraft: Pocket Edition 0.15.x.
- Protocolo de red: 84.
- CurseStone es un software de servidor y no implementa todas las mecánicas de Minecraft vanilla.
- Algunas características pueden requerir pruebas adicionales dentro del juego para verificar su compatibilidad completa con el cliente.
