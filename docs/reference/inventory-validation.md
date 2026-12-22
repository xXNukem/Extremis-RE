# EXT-INV-001 · Inventario, consumibles y taquillas

Auditoría del 22 de diciembre de 2026 sobre Extremis RE v0.5.3 `c18e382` con Vortex `b700d5f`. Los resultados siguientes corresponden al árbol de trabajo local. Se mantuvo la versión.

El [catálogo de 306 paredes](exe/campaign-panels.csv) da nivel, zona, sector, pared, desplazamiento en LAB, tipo, palabra original, centro de la cara, acceso, destino, contraseña, objeto, identificador y cantidad. Las últimas columnas explican la operación, la persistencia en partida y la opción de depósito del port. La [matriz de operaciones](../systems/items.md#locker-operations) y el [mapa de permisos de las 28 tarjetas](exe/code-terminals.md#nomenclatura-simplificada) completan la lectura.

## Evidencia y diagnóstico

**EXE-confirmed / DATA-confirmed.** [Taquillas y ranuras](exe/consumables-and-suit.md#locker-transactions) y [lectores](exe/code-terminals.md#tarjetas-físicas-y-permisos) documentan la revisión estática con hashes, offsets y condiciones. Se comprobaron los registros de los 30 niveles. Las reglas de [bomba y nidos](exe/nests-and-bomb.md), [gasto y avisos de batería](exe/colored-lights.md#optic-system-and-battery), [continuación](exe/password-continuation.md) y [cadencia](../systems/weapons.md) se apoyan también en investigaciones anteriores. No se midió una sesión DOS en vivo.

| Situación reproducida o auditada | Causa y corrección en el port | Clasificación |
| --- | --- | --- |
| X dejaba una reserva parcial que impedía recoger otra botella | La ruta de oxígeno deshabilitaba el intercambio con carga. Al aceptar se ofrece una segunda comparación. La reserva sustituida queda en la pared. El activo se mantiene | Corrección conforme al EXE |
| Pérdida de hasta 159 ticks por devolución | Una palabra de pared solo puede almacenar unidades enteras. `Level::panelTickRemainders` conserva el resto por panel. La API de palabra aislada rechaza el truncamiento. Ejemplos probados de 72001 y 143679 ticks | Adapted, más precisión que DOS |
| Reutilización de la botella menor o de otra dosis a vida máxima | Se mantienen las protecciones aprobadas de X, Z e inventario. Se compara en ticks y un punto de daño basta. Los rechazos no inician película | Adapted, reglas previas protegidas |
| Inyectores con 100/0, 0/100 y 100/100 indistinguibles | El dibujo confundía presencia con carga. Se muestran ranuras, estado y dosis. El HUD cuenta recipientes. Z busca la primera carga positiva y se puede elegir entre dos. Abrir o cancelar conserva la posición | Corrección visual y orden estable adaptado |
| Recipiente vacío recibido en un bolsillo con vacío y hueco | El intercambio vacío por vacío ocultaba el hueco. Solo se recupera un vacío en una ranura ausente. Con una dosis entrante se respeta el orden de ranura DOS | Adapted para recuperar recipientes |
| Taquilla vacía sin acción | Un depósito confirmado devuelve un suministro físico o un arma de reserva a la familia de taquilla correspondiente. La vacía de suministros en B101 S2 W25 protege la última E001 o E009 antes de la conexión 13. El selector DOS con tres tarjetas mantiene sus tres opciones | Adapted. En DOS el suministro vacío sale en el despacho |
| Equipo encendido con batería vacía y mensajes de activación al agotarse | Se conserva el modo al instalar una celda positiva. Dejarla, recibir cero o agotarla lo desactiva. Los avisos de carga baja y apagado describen el efecto | Corrección de estado y texto adaptado |
| Pérdida de armas al desactivar varias ranuras y hacer un cambio clásico | Se conservan las armas suspendidas y sus balas. Solo se devuelve la equipada. Una coincidencia con una familia oculta exige volver a activar las ranuras. Una oferta visible se reevalúa al cambiar de modo en pausa | Adapted. Se mantiene la cadencia de v0.5.3 |
| Clic fuera del botón o E en el mismo lote que una flecha | El clic se localiza en el panel renderizado. La navegación pendiente prevalece sobre E y una cancelación prevalece sobre la selección. Los botones ocultos no aceptan clics | Corrección de entrada |
| Bomba gastada sin sector, mapa sin código, bloqueo de inventario sin aviso | Se valida el sector antes de consumir, se limita la opción de códigos a suministros y armas, y se conecta la comprobación de enemigos de la sesión a I. Z y X siguen sus reglas propias | Correcciones de integración |
| Permisos al devolver una tarjeta | Se distinguen las conexiones desbloqueadas y los indicadores de seguridad ya adquiridos de los lectores que vuelven a exigir la tarjeta física. Las tarjetas repetidas ocupan huecos reales | Comprobación de reglas y regresión |

Los fallos iniciales quedaron registrados localmente en `build/ext-inv/red.log`, `properties/pre*.log`, `mode-red.log`, pruebas de interfaz y `lift-red.log`. Las pruebas de B101, clics y cambio de modo comprueban también defectos detectados durante la implementación. Las limitaciones anteriores que se sustituyeron fueron el redondeo de batería, la eliminación de armas suspendidas, el cierre obligatorio de un armario vacío y el acceso al mapa por la opción de taquillas. Se conservaron las comprobaciones de palabra, ausencia de duplicados, sonido único, cancelación y autorización de zona.

## Reproducción de CARTOON0

El código carga A009, nivel 10, con 900 de salud, dos inyectores de 100, arma 3 con 350 disparos y batería de 50400 ticks. La botella de referencia está en el nivel 9 B108 S16 W10. Los valores siguientes son ticks de oxígeno. Las filas corresponden a capturas reales del perfil 0.

| Operación | Activo | Reserva | Taquilla | Captura |
| --- | ---: | ---: | --- | --- |
| Inicio al 25 % con reserva llena | 72000 | 288000 | Fuera de zona | `00-start` |
| X, fin de película y X rechazado | 288000 | 72000 | Fuera de zona | `03-denied` |
| Abrir, comparar y cancelar | 288000 | 72000 | `1708` · 288000 | `05-exchange`, `06-cancel` |
| Aceptar y reabrir | 288000 | 288000 | `11c2` · 72000 | `07-taken`, `09-partial` |
| Oferta menor, No por defecto, elegir Sí | 288000 | 288000 | `11c2` · 72000 | `10-keep`, `11-return` |
| Recuperar, viajar al 10 y regresar al 9 | 288000 | 72000 | `1708` · 288000 | `12-restored`, `13-backtrack` |

La suma de los tres depósitos es 648000. En esta secuencia controlada no transcurrió un intervalo de respiración entre las operaciones. En el recorrido posterior de 30 zonas sí se descontaron 29 intervalos activos de 16 ticks, de 288000 a 287536. No se infiere una duración real en DOS de estos valores.

En A009, Z deja salud 1000 y cargas 0/100. Un segundo Z se rechaza. Tras un punto de daño el inventario usa la segunda ranura y deja 0/0. S29 W6 devuelve `2000` y el jugador conserva 100/0. Tras recoger DAM10 en S9 W11, la taquilla acepta la reserva del 25 %, la conserva tras un viaje y la devuelve. En S18 W12 el arma 3 pasa de 350 a 500 y queda `315e` en la pared. En C210 S7 W3 la batería pasa de 50400 a 144000 y queda el valor decimal 315. En A012 S22 W6 se recibe C004 a cambio de C003. Las trazas conservan los valores numéricos de cada fotograma.

## Cobertura por nivel

**Port-tested.** `native_panels` aborda localmente los 251 dispositivos distintos de ascensores y comprueba también las tablas de las 55 paredes de ascensor. Para cada una de las 166 taquillas verifica recogida, reapertura, cancelación, devolución, nueva recogida y reconstrucción del mundo. Compara la palabra de pared, las ranuras, munición de cada arma, cargas, modos y constantes vitales entre pasos. Los armeros usan intercambio clásico en este barrido.

En una segunda prueba, `campaignCards` inicia una única partida con el equipo inicial. Obtiene las 28 tarjetas físicas, sustituye las que ya no necesita, consulta los 26 lectores y sus páginas, desbloquea las 14 conexiones y activa las 16 seguridades. Genera 30 solicitudes de ascensor válidas y completa la decisión de embarque con N005. La ruta visita 1–7, vuelve al 6, sigue del 8 al 22, pasa en lanzadera al 23, visita 24 y 25, vuelve al 23 y sigue del 26 al 30. Usa la interfaz y las contraseñas conocidas. Las posiciones ante los paneles y la finalización de la película de vuelo son controladas por la prueba. El recorrido comprueba viabilidad del inventario y los permisos bajo esas condiciones. Quedan fuera el desplazamiento físico entre paneles, el tiempo de combate y la victoria.

| Nivel y zona | Código | Suministros | Armeros | Ascensores | Puertas C | Seguridad N | Consultas C | Mapas | Total |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 1 C200 | IJEKAH | 3 | 1 | 2 | 1 | 0 | 1 | 1 | 9 |
| 2 B101 | JBHGAD | 2 | 1 | 2 | 1 | 0 | 1 | 1 | 8 |
| 3 A002 | CJBAIK | 2 | 1 | 2 | 0 | 0 | 1 | 1 | 7 |
| 4 B103 | FIJGAD | 2 | 0 | 2 | 0 | 0 | 1 | 1 | 6 |
| 5 C204 | KADBEI | 2 | 1 | 1 | 1 | 0 | 1 | 1 | 7 |
| 6 D305 | JDKCHB | 0 | 0 | 3 | 0 | 0 | 1 | 1 | 5 |
| 7 E406 | JDEKBA | 2 | 1 | 1 | 0 | 0 | 1 | 1 | 6 |
| 8 C207 | CHIGAK | 2 | 1 | 1 | 0 | 0 | 1 | 1 | 6 |
| 9 B108 | HDGJAE | 1 | 0 | 2 | 0 | 0 | 1 | 1 | 5 |
| 10 A009 | IBGJAF | 2 | 1 | 2 | 0 | 0 | 1 | 1 | 7 |
| 11 C210 | AFBJDH | 2 | 1 | 1 | 0 | 0 | 1 | 1 | 6 |
| 12 B111 | JEAGHI | 1 | 1 | 2 | 0 | 0 | 1 | 1 | 6 |
| 13 A012 | ABFEKI | 5 | 2 | 2 | 1 | 0 | 1 | 1 | 12 |
| 14 B113 | AIDCJF | 1 | 1 | 3 | 0 | 0 | 1 | 1 | 7 |
| 15 C214 | EFGHJC | 3 | 1 | 3 | 0 | 0 | 1 | 1 | 9 |
| 16 D315 | IJHGBA | 4 | 3 | 2 | 1 | 0 | 1 | 1 | 12 |
| 17 E416 | EIABDC | 3 | 1 | 3 | 0 | 0 | 1 | 1 | 9 |
| 18 D317 | JFBADG | 4 | 1 | 2 | 0 | 0 | 1 | 1 | 9 |
| 19 F518 | AEDKGB | 5 | 1 | 2 | 1 | 0 | 1 | 1 | 11 |
| 20 H719 | KFGCJD | 4 | 2 | 1 | 0 | 0 | 0 | 0 | 7 |
| 21 G620 | KCFGIB | 10 | 3 | 2 | 2 | 0 | 1 | 1 | 19 |
| 22 H721 | HEAJDF | 18 | 3 | 1 | 3 | 16 | 0 | 1 | 42 |
| 23 I822 | GDEAJF | 5 | 1 | 3 | 1 | 0 | 1 | 1 | 12 |
| 24 G623 | HEFDKB | 2 | 0 | 1 | 0 | 0 | 1 | 1 | 5 |
| 25 H724 | JGCDIB | 1 | 1 | 1 | 1 | 0 | 1 | 1 | 6 |
| 26 H725 | CDAJKE | 3 | 0 | 2 | 0 | 0 | 1 | 1 | 7 |
| 27 F526 | EFIBAG | 6 | 2 | 1 | 0 | 0 | 1 | 1 | 11 |
| 28 I827 | BHAJKG | 2 | 0 | 2 | 1 | 0 | 1 | 1 | 7 |
| 29 F528 | HJKDCF | 1 | 1 | 2 | 0 | 0 | 0 | 1 | 5 |
| 30 G629 | FKIEJG | 24 | 12 | 1 | 0 | 0 | 0 | 1 | 38 |
| **Total** | | **122** | **44** | **55** | **14** | **16** | **26** | **29** | **306** |

## Matriz de regresión

| Prueba | Estados y verificaciones |
| --- | --- |
| [inventory_properties](../../tests/inventory_properties.cpp) | 512 semillas de `0x45585400` a `0x455855ff`, 640 pasos por semilla. Cada paso contrasta un modelo separado con todos los huecos, constantes vitales, modos, armas, munición, HUD, palabras y restos de las 24 taquillas sintéticas. Consume oxígeno, gasta batería, dispara, aplica daño y contabiliza usos. Valida origen, rechazo de términos alterados, previsualización sin confirmar y recargas |
| `inventory_properties --all-injectors` | 4097 × 4097 pares ordenados de −1 y todos los valores 0–4095. Vida completa, un punto de daño y muerte. Uso automático, individual e índice inválido. Recepción de 0, 1, 100 y 4095. Depósito y recuperación de cada recipiente. El CTest normal toma el subconjunto de 25 pares con −1, 0, 1, 100 y 4095 |
| [locker_session](../../tests/locker_session_tests.cpp) | Las nueve parejas de ausente, vacío y cargado con vida completa y un punto de daño por Z, inventario, elección y cancelación. Comparación de oxígeno y retorno, depósito fraccional, clics, teclado en el mismo lote, cambio de modo, tarjetas repetidas, huecos, B101, bloqueo de I, rechazo de bomba y código del mapa |
| [original_interactions y native_panels](../../tests/interaction_tests.cpp) | Matriz anterior por nivel, teclado correcto e incorrecto, lectores, rechazo, cancelación, ranuras físicas, diferencias de un tick, píxeles de los paneles y nombres localizados. Efectos y persistencia de los indicadores de seguridad |
| `original_items_inventory`, `survival_session`, `player_vitals`, `original_motion_detector` | Carga ausente, cero, parcial, completa y agotada. Límites 1, 159, 160, 161, 71999, 72001, 143999, 144000, 287999 y 288000, máximo codificable de batería y oxígeno fuera de rango junto con la prueba de propiedades. Usos repetidos y pausa |
| `equipped_weapon_fire`, `native_weapon_fire`, `placed_bomb_clock`, `native_continuation`, `native_shuttle_session` | Cadencia y munición real, fusible y eventos, plantillas de continuación, requisitos y transición de lanzadera |
| [Sesiones instrumentadas](../../tools/inventory_playback.py) | Bucle de aplicación, eventos SDL, sonido desactivado, paneles, películas, estados de simulación, pausa, viajes, muerte, continuación y nueva partida. Captura del renderizador y CSV por fotograma. La comparación de HUD en las pruebas generativas es de estado. Los píxeles se comprueban por separado |

**Resultado generativo.** 327680 operaciones, 156548 transferencias (41325 depósitos incluidos), 17392 previsualizaciones canceladas, 51237 rechazos y 10307 reconstrucciones del mundo. El resto son acciones de juego. Por familia se registraron 20970 transferencias de batería, 28381 de oxígeno, 18241 de inyectores, 19787 E, 13095 C, 6607 N, 1807 bombas y 47660 armas. Los 16785409 pares ordenados de la prueba exhaustiva independiente pasaron en Release.

## Ejecuciones y capturas

| macOS ARM64 | Motor | Resultado |
| --- | --- | ---: |
| Referencia Release v0.5.3 | GPU habilitada | 148/148 |
| Debug | GPU habilitada | 151/151 |
| Release | GPU habilitada | 150/150 |
| Release | Solo CPU | 143/143 |
| Debug con ASan y UBSan simultáneos | GPU habilitada | 151/151 |
| Python, descubrimiento en tests | Herramientas | 18/18 |

Compilación de validación con `-Wall -Wextra -Wpedantic`. La variante instrumentada por sanitizadores usa `-fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all`. La primera ejecución integral de desarrollo identificó una prueba que esperaba que una taquilla vaciada siguiera cerrada. Se actualizó para cancelar explícitamente el depósito antes de probar Z. La tabla recoge las repeticiones finales. El análisis de 111 unidades C++ afectadas con clang-tidy terminó sin diagnósticos del proyecto. Los avisos procedían de cabeceras SDL3.

Cada perfil se ejecutó por CPU y Metal. Los perfiles 0–3 omiten el código de taquilla y los perfiles 4–5 lo introducen. Se conservaron los modos de iluminación original, Vortex y apagada en perfiles distintos. El perfil 1 activa también el efecto de sangre ampliado. El 2 usa controles clásicos, desactiva suelo y techo y usa escala 1. Los demás usan escala 2. El 3 activa varias armas.

| Perfil | Idioma y nombres | Tamaño y aspecto | Ojo de pez y campo visual | Fotogramas / PNG por renderizador |
| --- | --- | --- | --- | ---: |
| 0 | ES originales | 960×720, 4:3 | No, 70° | 886 / 52 |
| 1 | ES simplificados | 1280×720, 16:9 | Sí, 70° | 822 / 49 |
| 2 | FR originales | 1260×540, 21:9 | Sí, 120° | 822 / 49 |
| 3 | EN simplificados | 960×600, automático | No, 60° | 822 / 49 |
| 4 | FR simplificados | 1280×720, 16:9 | No, 70° | 1276 / 54 |
| 5 | EN originales | 960×720, 4:3 | No, 70° | 1276 / 54 |

Los 12 pases actuales produjeron 11808 fotogramas de juego y 614 PNG. Las seis parejas de trazas CPU/Metal coinciden byte a byte. En ningún fotograma con panel activo avanzaba la simulación. La referencia produjo 2144 fotogramas y 212 PNG con un recorrido más corto. La [herramienta de galería](../../tools/inventory_gallery.py) enlaza las imágenes, cantidades y CSV locales. Compara los mismos dos puntos antes y después y muestra el resto de las operaciones por pares. Se compararon además 36 imágenes de películas de uso con la referencia del mismo perfil y renderizador. Coinciden en RGB. CPU frente a Metal difieren en los perfiles 2 y 3 tanto antes como después. La comparación de píxeles se limita a estas muestras.

### Repetición local

Desde la raíz, con CMake, Unix Makefiles y los recursos en la carpeta indicada. El directorio de compilación puede cambiarse. La herramienta necesita las órdenes de compilación y enlace generadas para su propia copia de prueba.

```sh
lab="$HOME/Desktop/In_Extremis/GAME.LAB"
out=build/ext-inv/live
cmake -S . -B "$out" -G "Unix Makefiles" -DCMAKE_BUILD_TYPE=Release \
  -DEXTREMIS_USE_INSTALLED_VORTEX=OFF -DEXTREMIS_VORTEX_SOURCE_DIR="$PWD/external/Vortex-Engine" \
  -DVORTEX_ENABLE_GPU=ON -DEXTREMIS_TEST_DATA_DIR="$(dirname "$lab")/DATA" \
  -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
cmake --build "$out" -j4
ctest --test-dir "$out" --output-on-failure
"$out/inventory_properties" --all-injectors
python3 tools/inspect_items.py "$(dirname "$lab")" --campaign-csv > "$out/catalog.csv"
cmp "$out/catalog.csv" docs/reference/exe/campaign-panels.csv
python3 tools/inventory_playback.py "$out" "$lab"
python3 tools/inventory_gallery.py "$out"
open "$out/gallery.html"
```

Para repetir solo el caso principal se admite `--backend gpu --profile 0`. La comparación con v0.5.3 utiliza su propia compilación y una copia de fuentes de esa revisión con `--before <fuentes> --output "$out/before-playback"`. La herramienta prepara copias instrumentadas bajo el directorio de compilación. No se enlaza código de captura en el juego habitual. La ruta de lanzamiento normal es `./build/release/EXTREMIS-RE "$HOME/Desktop/In_Extremis/GAME.LAB"`.

## Arquitectura y alcance pendiente

**ARCH-013/014, COMPLIANT.** Autorrevisión y revisión independiente. El submódulo seleccionado en las cachés de CMake es `external/Vortex-Engine` en `b700d5f`. Extremis conserva las decisiones en [Inventory](../../src/extremis/gameplay/player/player_inventory.cpp), [World](../../src/extremis/gameplay/items/level_items.cpp) e [ItemSession](../../src/app/session/item_session.cpp). [El viaje](../../src/app/session/session_travel.cpp) guarda el nivel saliente, carga la instantánea al volver y vacía las visitas al reiniciar. El estado de previsualización se destruye al cerrar o cargar. El código de continuación sigue seleccionando una plantilla. No se escriben los cambios en el LAB original.

[Eventos SDL](../../src/app/session/session_events.cpp) → [entrada modal](../../src/app/session/item_input.cpp) → confirmación en sesión → [panel original](../../src/extremis/ui/original_interactions.cpp). La conversión de entrada reutiliza el diseño de la superposición y `centeredFrame` de Vortex. La presentación usa los mecanismos de composición existentes, con los mismos propietarios de texturas, paletas y recursos en CPU y GPU. La película utiliza la secuencia de fotogramas existente. No se añadieron recursos persistentes en el motor, cambios de backend, hilos ni excepciones arquitectónicas.

**Estado local.** Base `c18e382`, cambios de código, pruebas, herramientas y documentación sin confirmar. Se amplió el borrador local conservando sus bytes previos. La comparación de huellas de los cambios y archivos sin seguimiento del motor, respaldos locales y listas de stash coincidió antes y después. Se mantuvo la copia independiente del motor sin editar. El submódulo conserva su respaldo previo sin seguimiento. Resultados, material original y capturas quedan fuera de los archivos versionados.

**Aceptación pendiente.** El controlador de pruebas usa una ventana oculta, foco simulado, eventos programados, pasos de 0,1 s, enemigos inactivos y posiciones y destinos dirigidos. El perfil 0 cubre la pausa, el barrido de zonas, la muerte y la continuación desde menú. La prueba de permisos anterior verifica las rutas de forma independiente. Falta jugar la campaña de principio a fin con combate, movimiento y controles físicos, contrastar en DOS los tiempos y la presentación, revisar legibilidad y sonido en hardware real y validar Windows nativo. Los perfiles gráficos son representativos. No se ha recorrido el producto cartesiano de todas las preferencias.

## EXT-INV-002

**DAM10 en el HUD, 22 de diciembre de 2026.** La referencia para esta ampliación es el árbol local con EXT-INV-001, incluidas sus modificaciones sin confirmar. Sus 150 pruebas Release pasaban aunque la vista de supervivencia omitía la bomba y la confirmación de uso salía de la función de dibujo antes de presentar el objeto. Las siete pruebas dirigidas fallaron al introducir las nuevas aserciones con el campo visual todavía a su valor por defecto. Las siete pasaron con la corrección.

**Evidencia.** La [traza estática y la identificación de los gráficos](exe/nests-and-bomb.md#dam10-equipment-indicator) documentan la condición, posición, orden y copia opaca. El estado de la bomba lo proporciona `Inventory::mine()`. El indicador se obtiene en cada llamada a `SurvivalSession::hudState()`. Una bomba colocada en el mundo tiene su propio estado. El depósito en una taquilla de suministros vacía y la protección frente a sectores inválidos proceden de EXT-INV-001.

| Caso | Resultado comprobado |
| --- | --- |
| Partida nueva y reinicio | Nivel 1, ranura −1, icono apagado, silueta `INVENT_A[15]` en I |
| 16 continuaciones | Solo `ZENDOR56` da una bomba de valor 100, en el nivel 5. Se comprobaron las plantillas y el cambio entre esta y `CARTOON0` |
| I, bolsillo de bomba | `INVENT_A[22]` al llevarla, también al seleccionar ambas opciones de uso. La etiqueta de estado no acepta clics. Cancelar conserva la bomba |
| `CARTOON0`, nivel 10, S9 W11 | Al confirmar la recogida, `6064` pasa a `ffff` y la ranura a 100 en el mismo fotograma. El primer HUD descubierto muestra el icono. Una segunda bomba permanece en origen |
| Nivel 11, S10 W7, vuelta al 10 | La tercera tarjeta completa el panel con botella, dos inyectores, batería y bomba. Se comprobó el rectángulo libre con la batería en reposo y encendida |
| Devolución y nuevo viaje 10 → 11 → 10 | Cancelar conserva el objeto. Confirmar deja la ranura en −1 y el panel en `6064`. Sigue allí al regresar. Recuperarlo restaura el icono |
| Colocación | El rechazo sin sector conserva el icono. La aceptación en un sector válido consume una bomba, produce un solo evento y restaura el hueco y la silueta |
| Muerte con bomba y continuación | En el perfil 0 de CPU y Metal se capturó GAME OVER tras `ZENDOR56`. Continuar con `CARTOON0` repone el estado de su plantilla y taquilla |

**Pruebas.** [HUD](../../tests/hud_tests.cpp) compara todo el fotograma con el resultado esperado al añadir y retirar los 285 píxeles. [Interfaz](../../tests/interaction_tests.cpp) contrasta los 34×60 píxeles de cada estado con el recurso original en los tres idiomas. [Supervivencia](../../tests/survival_session_tests.cpp), [taquillas](../../tests/locker_session_tests.cpp) y [continuación](../../tests/continuation_tests.cpp) cubren transiciones, ratón, teclado y plantillas. El modelo de [propiedades](../../tests/inventory_properties.cpp) comprueba también el indicador durante 327680 operaciones, incluidas 1807 transferencias de bombas.

**Capturas de la aplicación.** El [controlador de prueba](../../tools/inventory_playback.py) llama a SDL_RenderReadPixels sobre la presentación real. La secuencia de bomba usa foco simulado, eventos SDL, pasos fijos de 0,1 s, enemigos inactivos, códigos de taquilla omitidos y destinos y posiciones dirigidos. Recarga las plantillas originales y fuerza la falta de sector para la prueba negativa. La instancia de producción conserva sus entradas y reloj. Para cada perfil `p` de 0 a 35 se ejecutan CPU y Metal.

- `p % 4` selecciona 4:3 (960×720), 16:9 (1280×720), 21:9 (1260×540) o automático (960×600). Los dos panorámicos usan ojo de pez.
- `(p // 4) % 3` selecciona español, inglés o francés.
- `p // 12` selecciona iluminación original, desactivada o Vortex.

Las 72 ejecuciones produjeron 19154 fotogramas de juego y 1804 PNG por versión. Las trazas coinciden byte a byte entre CPU y Metal y entre versiones. De las 1804 parejas, 508 sin bomba quedaron idénticas, 648 cambiaron únicamente en el icono y 648 corresponden al bolsillo de la bomba. Al muestrear el centro de los 285 píxeles lógicos en las 648 comparaciones del icono se obtuvo el gráfico original completo. A 960×600, el ancho teórico de 37,5 píxeles físicos ocupa 38 en CPU y 37 en Metal. Es una diferencia de redondeo en la presentación. Una segunda ejecución de los 72 perfiles comprobó además la bandera del HUD en cada fotograma, incluso durante las animaciones de taquilla.

**Regresión macOS ARM64.** CTest con recursos originales, GPU Release 150/150, GPU Debug 151/151, CPU Release 143/143 y Debug con ASan y UBSan 151/151. Python 18/18. Se repitieron también los 12 recorridos generales de EXT-INV-001, con 11808 fotogramas, 614 PNG y trazas CPU/Metal idénticas. Clang-tidy sobre 64 unidades sin diagnósticos del proyecto, con avisos en las cabeceras SDL3. La Release habitual y la independiente usan `external/Vortex-Engine` en `b700d5f` y GPU activada. La mediana de nueve tandas alternas de 100000 composiciones del HUD en Release fue de 3,215 μs antes, 3,167 μs después sin bomba y 3,276 μs después con bomba. Es una medición aislada de `Renderer::draw` con el resto del equipo completo.

**Reproducción.** Con la compilación Release y las variables de [repetición local](#repetición-local), estos comandos generan la hoja de contacto y las capturas en directorios locales. Para una sola pareja de renderizadores se puede añadir `--profile 0`.

```sh
python3 tools/inspect_hud.py --equipment --data-dir "$(dirname "$lab")/DATA" \
  --exe "$(dirname "$lab")/EXTREMIS.EXE" --output build/hud-debug/ext-inv-002
python3 tools/inventory_playback.py "$out" "$lab" --bomb
```

**ARCH-013/014, COMPLIANT.** Autorrevisión de esta ampliación. El juego aporta el estado, el orden y las coordenadas. Se reutilizan `vortex::IndexedOverlay` y la presentación existente de CPU y GPU. La galería local de esta ejecución está en `build/ext-inv-002/index.html`. La comparación en DOS en vivo, el manejo físico y Windows nativo quedan sin verificar. La animación DOS de armado sigue pendiente por separado.
