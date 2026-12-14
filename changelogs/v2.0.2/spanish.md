# CurseStone v2.0.2 Release

Cambios desde la versión v2.0.1.

### Añadido
- Soporte para MCPE 1.1.x: protocolos 110, 111, 112 y 113 (versión de red 1.1.7).
- Capa RakNet actualizada para clientes MCPE 1.1.x.
- 76 paquetes nuevos del protocolo 1.1.x, entre ellos play sound y set title.
- Handshake de resource packs 1.1.x y registro de comandos (`AvailableCommands`).
- Serialización de chunks en el formato de subchunks 1.1.x.
- Sistema de resource packs: carga de la pila `resource_packs` y entrega a través del handshake de login 1.1.x.
- Conjuntos de constantes de sonidos y eventos de nivel de 1.1.x.
- Comando `/seed`.
- Comando vanilla `/title`.
- Registro de los items restantes de 1.1.x (76 items nuevos), solo registro: sus funciones aún no están implementadas.
- Registro de los bloques de paleta restantes de 1.1.x, incluidos muros y puertas de madera, solo registro: sus funciones aún no están implementadas.
- Catálogo creativo reconstruido con el orden vanilla de 1.1.x.
- Sincronización de la metadata de la mecha del TNT activado hacia los espectadores.
- Sonido y partícula de explosión transmitidos a los clientes.
- Interruptor de traza `client-debug`.

### Cambiado
- El cliente objetivo pasa de Minecraft: Pocket Edition 0.15.x a **1.1.x**.
- Los sonidos de colocar bloques, explosiones, arco y cofres (abrir/cerrar) viajan por el canal de eventos de sonido de 1.1.x.
- El autosave de los archivos de jugador se mueve fuera del hilo principal del juego.
- La descarga de chunks se difiere con una cola de unload.

### Corregido
- Codificación de red: NBT como little-endian plano y en sabor varint, varints completos para valores cuyo byte bajo no tiene el bit 7, bloques en fixed-int y coordenadas de bloque con la codificación de la época.
- Los arrays de secciones de chunk se transponen al orden de lectura del cliente.
- Contenido especial de contenedores: se envía el id de entidad del jugador.
- JSON del registro de comandos cerrado en un solo documento, con alias anunciados.
- Los argumentos de comandos escritos por el cliente ahora llegan al despacho.
- Atributo de velocidad de movimiento incluido en la sincronización de atributos al aparecer.
- Nombres de atributos e ids de partículas que resuelve el registro del cliente 1.1.x.
- Flags de auto-jump y respiración anunciadas como las honra el cliente 1.1.x.
- Sueño: ventana de cama abierta en el tick nocturno vanilla, metadata y ocupación de cama acordes a 1.1.x, bit de sueño que honra el cliente 1.1.x y eliminado el duplicado de despertar con eid 0.
- TNT: cadencia de sincronización de posición ajustada al comportamiento de 1.1.x.
- Cofres: cofres dobles emparejados por la ruta de anuncio de tiles, pares enlazados en runtime desde el chunk, aparición del tile de cofre detrás del update de bloque y reparación de tiles condicionada a un slot libre en el registro.
- Se conserva la distancia de caída durante los frames de hover en costuras.
- El chunk cache seguía drenando y el pipeline de chunks queda acotado cuando el guardado se atrasa; los chunks en vuelo cuentan contra el presupuesto de memoria.
- Parámetros del allocator fijados antes de iniciar los hilos.
- Arreglado el Metadata y flags de Nametag para la 1.1.x

### Notas
- Comparado contra la v2.0.1.
- Los items y bloques nuevos de 1.1.x están registrados, pero todavía no tienen sus funciones implementadas.
- Cliente objetivo: Minecraft: Pocket Edition 1.1.x.
- Protocolo de red: 113 (se aceptan también 110, 111 y 112; los clientes 0.15.x, protocolo 84, ya no son compatibles).
- CurseStone es un software de servidor y no implementa todas las mecánicas de Minecraft vanilla.
- Algunas características pueden requerir pruebas adicionales dentro del juego para verificar su compatibilidad completa con el cliente.
