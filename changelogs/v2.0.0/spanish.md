# CurseStone API v2.0.0 Release

Cambios desde la versión Beta v1.0.3.

### Añadido
- Plugins nativos de C++ cargados como librerías `.so`/`.dll` simples, reconstruidos sobre una API de plugins C versionada: el descriptor del plugin cruza el límite de la DLL como C-ABI puro, y el servidor publica una tabla de funciones `CsServerApi` cuyo par mayor/menor los plugins comparan contra el suyo al cargar.
- El SDK de plugins basado en clases: `cs::Plugin` con la macro `CS_PLUGIN` y la carga ordenada por dependencias, la fachada `cs::Server` que entrega gestores, mundos y jugadores reales, `getPlugin(name)` entre plugins con servicios con nombre exportables, y el núcleo exportado como `libcursestone-sdk` con visibilidad `CS_API`.
- Un descriptor de API que alimenta ambas superficies de plugins: todas las vinculaciones escritas a mano migradas al descriptor (log, server, player, scheduler, plugin, toda la superficie de World, data, commands, registries y events), del que se generan los trampolines de Lua y el stub de LuaLS, de modo que un miembro faltante del núcleo rompe la compilación en lugar del runtime.
- La carpeta de SDK portable con compilación de plugins en un comando (`build.sh` / `build.bat`, sin CMake) incluida en cada paquete del SDK, y el modo monolítico, que enlaza todo el núcleo dentro del ejecutable CurseStone en Linux y Android para que los plugins resuelvan cada símbolo del SDK contra el archivo único; el par exe + `cursestone-sdk.dll` de Windows se mantiene.
- Los registros de plugins: tipos de entidades, ítems, bloques, recetas, generadores y efectos registrables desde plugins; oyentes de eventos con prioridades, `ignoreCancelled` y eventos personalizados; y hooks opcionales de `PacketReceive`/`PacketSend` tras una doble puerta de capacidades.
- El motor de entidades genérico: las fábricas del registro generan subclases de `Entity` construidas por plugins con spawn por espectador, nametag, skin, NoAI, look-at y movimiento; el `PlayerInteractEntityEvent` cancelable; los cuerpos de entidades persisten como estado de chunk entre recargas y reinicios; y `Player::getPlayerSkin()` devuelve ambas cadenas de skin en una llamada.
- El Nether, generado con el pipeline de terreno vanilla y enviado con su lava asentada.
- Mundos LevelDB con el formato real de MCPE: un motor LevelDB integrado, los registros de chunks heredados y un ciclo de vida completo de level.dat.
- Persistencia de mobs dentro de los archivos de región del mundo — una lista de entidades por chunk reemplazando `mobs.dat` — y los mobs como cuerpos golpeables y eliminables a través de un único pipeline de daño con `EntityDamage`/`EntityDamageByEntityEvent` cancelables, el flash de daño de la época y el retroceso.
- El sistema de metas de MCPE 0.8.1 reemplazando la IA de mobs antigua (selector de metas, controles de movimiento y pathfinding), escalado con perfiles por especie, reflejo de pánico, natación en banda, steering y simulación por niveles; flotabilidad y natación en el agua, la separación de orientación cuerpo/cabeza, el asentamiento en suelo con NoAI y el balanceo de nado.
- Los sistemas de explosiones y TNT activada de la referencia: rayos de explosión calificados contra las resistencias de bloques de la referencia, jugadores, mobs, ítems tirados y cuerpos de TNT empujados por la explosión, y la mecha y el hinchado del creeper vanilla.
- El modelo de daño de la referencia: modificadores de daño en `EntityDamageEvent`, daño cuerpo a cuerpo según el ítem en mano, un único pipeline de ataque para melee, flechas y daño de entidad, y daño de caída de la época.
- Experiencia vanilla: puntos de XP con la curva de niveles de la época, retardo de recogida de orbes, botellas de experiencia y orbes con física de lanzables vanilla.
- Pociones lanzables vanilla: volumen de salpicadura con todos los mobs afectados, escalado de duración de la época, absorción real mediante el atributo `generic.absorption`, reglas de reemplazo vanilla, y el comando `/effect` (aplicar, quitar, limpiar).
- Texto traducible por el cliente vía `TYPE_TRANSLATION`: textos de entrada/salida, cama, motivos de kick, guardado y permisos, mensajes de muerte del cliente, formatos de chat y `/say` vanilla, feedback de comandos desde la tabla de idioma del cliente, y el color rojo para los errores de comandos.
- Alias de comandos: atajos del operador en `cursestone.yml` más la API de alias para plugins, con los atajos integrados (`/ver`, `/pl`, `/tp`, `/gm`, `/?`) plegados en la infraestructura de comandos.
- Una API real de construcción de bloques para plugins (`setBlocks`/`getBlocks` en lote, coordenadas corregidas por piso), retirando el comando `/worlds`.
- Una API de partículas del protocolo 84 (un tipo por partícula) y la jerarquía de niveles/sonidos de la referencia reproducible desde las APIs de mundo y plugins.
- El texto flotante reconstruido como un único portador invisible de jugador falso con la API de etiquetas estilo de la era clásica: etiquetas multilínea, sincronización de espectadores y modos de seguimiento.
- Análisis forense de crashes del cliente (cortafuegos de bytes malos, cola de cable por cliente, volcados de pérdida) y expulsión de tráfico abusivo a nivel de socket (presupuestos de frecuencia por endpoint y por fuente con ritmo escalonado, más una cadencia de RakLib adaptativa ante inundaciones).
- El Motor de Diagnósticos: diagnósticos estilo compilador con fragmentos de código reales, una consola coloreada minimalista, arranque por etapas con resumen de problemas, y un volcado de log asíncrono sin lag.
- Pregeneración del spawn en el arranque, un carril rápido asíncrono para el trabajo de generación orientado al cliente y el pool configurable de `async-workers`; detección de CPU en runtime que impulsa kernels de ruido AVX2/NEON bit-exactos contra la ruta escalar, y la caché de terreno LRU por fragmentos con deduplicación de builds en curso.
- Ítems tirados preexistentes enviados a los jugadores que entran en rango, con el volumen de recogida vanilla, el id real del recogedor en `TakeItemEntityPacket` y la animación de absorción de recogida.
- El medidor de entidades de `/status` — conteos de entidades por familia (mobs medidos contra `max-mobs`, ítems, proyectiles, XP, física, texto flotante, entidades de plugins) — y el conteo de tile entities por mundo.

### Cambiado
- Un solo sistema de versiones: la versión de release de CurseStone y la versión de la API de plugins son el mismo número, `CURSESTONE_API` (ahora 2.0.0); `/version` muestra "CurseStone API 2.0.0" y la versión del proyecto CMake se deriva de esa definición.
- El envío de chunks, la serialización de chunks por cable y la E/S de paquetes salieron del hilo de tick (cada hilo con nombre), y se eliminó el impuesto de asignación por paquete, el reciclado de buffers de la capa de paquetes y las copias de la lista de jugadores en cada difusión.
- Los tiles se indexan por chunk para que el envío, el guardado y la expulsión dejen de escanear el mapa del mundo entero, y la ruta de autosave NBT dejó de copiar todo dos veces.
- `/save` ya no bloquea el hilo principal (drenaje presupuestado con progreso, colas a ritmo controlado, watchdog de stop), las lecturas puntuales de LevelDB leen un bloque desde una vista de tabla en caché, y las sondas de etapas de SaveProfiler exponen todo el pipeline de guardado en `/status`.
- El barrido de relight está presupuestado y las actualizaciones de bloques de líquidos se agrupan durante las tormentas de chunks.
- Las estadísticas de IA de mobs y el progreso de pregeneración del spawn se reportan solo en modo debug, y la consola volvió al mínimo orientado al operador con todo el rastro detrás de él.
- La ABI C antigua de plugins fue retirada: los plugins nativos cargan por el punto de entrada de la API C sin validación de hash de ABI, y ya no se calcula ni estampa ningún hash de ABI.
- Una fila de entidad genérica (con el conjunto de campos NBT clásicos) para mobs y cuerpos de plugins; el sistema de NPCs especializado fue eliminado en favor del motor de entidades genérico.
- La compuerta de frecuencia del chat se eliminó para que los mensajes rápidos lleguen, y la consola coloreada perdió su línea en blanco fantasma mientras refleja el chat del juego.
- Los builds de Linux x86-64 son portables entre hosts (anclados a un sysroot de glibc 2.31), y las costuras POSIX del motor LevelDB pasan por shims de plataforma para que Windows compile y guarde como el resto.

### Corregido
- Los cofres generados invisibles en el cliente 0.15: el stream de chunks lleva su NBT de tiles en un único canal ordenado, los tiles de los chunks enviados se re-sincronizan tras el spawn, y el compuesto de spawn de cofre de la época llega al cliente; la fragua del herrero de la aldea vuelve a renderizarse.
- El SIGSEGV al entrar por ids de bloques no registrados: `Block::get()` nunca devuelve null y los ids que traen los mundos reales están registrados.
- El traspaso de visibilidad de jugadores entre mundos (el cuerpo que sale deja los espectadores del mundo anterior, la llegada alcanza a los del destino) con puertas por mundo, y el reloj del cliente se fija a la hora del mundo destino en cada transporte.
- El retroceso eliminado por basura Inf no inicializada en posición/movimiento de entidades; el flash de daño llega a los espectadores incluido el atacante creativo; una escritura de slot del arco ya no mueve la posición sostenida ni borra el enlace.
- Ítems tirados: el volumen de recogida vanilla, el movimiento de lanzamiento de la época para los drops de jugadores, el hundimiento de caída libre en el agua con corrientes de cualquier profundidad y el arrastre del flujo, y la flotabilidad vanilla y el movimiento inicial de los orbes de XP.
- Creepers: la dirección de hinchado que el cliente vanilla rastrea, el reinicio del hinchado para que el flash de daño y la muerte se rendericen bien, y la mecha armada mientras un jugador en supervivencia está cerca.
- Movimiento de mobs: colisión barrida por todo el volumen de movimiento, sondeo del borde frontal para los saltos de subida, feedback de golpe de la época, velocidades vanilla, rotación del cuerpo y física por tick; y la puerta de residencia de chunks que desplazaba las coordenadas dos veces.
- La ventana de inmunidad de mobs leída en el tick cero del servidor, los rayos de explosión calificados contra las resistencias de bloques de la referencia, el movimiento de la TNT sincronizado con la cadencia de actualización de la referencia, y las víctimas de la explosión empujadas tras el intento de daño.
- Daño de caída alineado con la fórmula de la referencia; las pociones instantáneas de salpicadura llegan a plena fuerza; paquetes REMOVE de efectos a cero; el tick de hambre de la época; velocidad de minado, tope de resistencia y boost de vida de la época; velocidad y lentitud ahora cambian el movimiento real de los mobs.
- Un bloque que cae al aterrizar en un líquido ya no reemplaza el líquido; `isChunkLoaded` ya no toma coordenadas de chunk como coordenadas de bloque; un envío bloqueado en el socket ya no condena al resto (`MSG_DONTWAIT`).
- La generación concurrente reproduce exactamente el orden de chunks vanilla (tres carreras de estado compartido corregidas, los derrames de vecinos tomando solo el mutex del store), y los kernels NEON usan la conversión ACLE `vcvtq_s32_f32`.
- Windows: la compilación del cargador de plugins nativos, el descriptor del plugin cruzando DLLs como C-ABI puro, el rechazo de mezclas Debug/Release del CRT, tres problemas de enlazado monolítico, y las costuras POSIX faltantes (`dirent.h`, el `rename()` de UCRT que no sobrescribía) detrás de shims de plataforma.
- Texto: el marcador `%` en las claves de `TYPE_TRANSLATION`, y los prefijos de color mantenidos sin él.

### Notas
- Comparado contra la Beta v1.0.3.
- Un solo sistema de versiones: la versión de release de CurseStone es la versión de la API de plugins — CurseStone API 2.0.0. Los plugins estampados para una API mayor antigua se rechazan al cargar y deben recompilarse contra el SDK 2.0.0.
- La ABI C antigua de plugins fue retirada; los plugins nativos cargan por la tabla de funciones C versionada, y no se valida ningún hash de ABI.
- Cliente objetivo: Minecraft: Pocket Edition 0.15.x.
- Protocolo de red: 84.
- CurseStone es un software de servidor y no implementa todas las mecánicas de Minecraft vanilla.
- Algunas características pueden requerir pruebas adicionales dentro del juego para verificar su compatibilidad completa con el cliente.
