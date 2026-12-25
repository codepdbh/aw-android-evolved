# Estado del port

Cada línea dice qué se comprobó y cómo. Lo que no se ha probado, lo dice.

| Parte | Estado |
|---|---|
| Ejecutables del disco USA/Europa | Verificados por SHA-256 con `tools/check_aw_xex.py` |
| Recompilación (`setup/recomp_wsl.sh`) | Hecha: 207 y 204 archivos, 210 y 230 tablas, 415 errores conocidos en cada uno, las mismas cifras que el disco de referencia |
| Bibliotecas de campaña y multijugador (ARM64) | Compiladas con el NDK 28.2 |
| App propia (`com.androidevolved.aw`) | Compila y pasa sus pruebas unitarias |
| Launcher | Probado en el Redmi Note 8: configuración, permisos y arranque |
| Elegir la carpeta del juego y jugar desde ella sin copiarla | Probado en el Redmi Note 8 |
| Controles táctiles con iconos | Probados en el teléfono: gatillo, X, clic del joystick derecho, y el joystick derecho mueve la cámara |
| Editor de controles | Probado: el botón del lápiz lo abre, los botones se arrastran, la posición se conserva al reiniciar y se puede restablecer. Los deslizadores de tamaño y transparencia aparecen; su efecto no se ha comprobado |
| Imagen en la partida | Correcta. Antes salía negra: ver abajo |
| Campaña en el Redmi Note 8 | Se juega con Turnip (su driver de fábrica, 512.502, no tiene *descriptor indexing*). Solo se ha jugado el comienzo de Seúl |
| Multijugador en el Redmi Note 8 | Arranca en español. Una partida de duelo por equipos en Retreat con 6 bots se jugó dos minutos sin cierres. Por internet, sin probar |

## Rendimiento en el Redmi Note 8

25 de diciembre de 2026, con los ajustes de fábrica de la app. La escena 3D
baja de resolución cuando el chip gráfico va tarde: hasta el 50 % de 832x480,
y hasta el 42 % solo si aun así no llega a 30 fps.

| Escena | fps por segundo |
|---|---|
| Cápsula del comienzo de Seúl, la más pesada medida | mediana 34-35, mínimo 28-29 |
| Ciudad bajo ataque (medido antes del paso del 42 %) | mediana 31, de 30 a 34 tras el primer segundo |
| Andar, girar y disparar en interiores (ídem) | de 30 a 52 |
| Multijugador, Retreat, 6 bots | mediana 42, mínimo 29 |
| Multijugador, primera vez que se ve un efecto | baja a 21-29 unos segundos mientras se compilan sus shaders |

La misma cápsula daba 16-17 fps sin los ahorros de `ApplyMemoryDefaults`
(`runtime/android/perf.cpp`). El coste es sobre todo de vértices, por eso
bajar la resolución ayuda poco. No dieron nada apreciable: anisotropía 1,
`TU_DEBUG=sysmem` y los ajustes de niebla, luces y efectos del motor.

## Galaxy S25 Ultra

Adreno 830, Android 17, 25 de diciembre de 2026. La v0.2.0 mostraba ruido:
Turnip no reconocía cómo guarda el sistema el búfer de pantalla
(`patches/turnip-android-buffers.patch`). Corregido, el comienzo de la campaña
se juega a 120 fps con la escena a tamaño completo y no se cerró en los minutos
que se probó. Con el controlador del teléfono se ve bien, pero el juego se
cerró dos veces en menos de un minuto de partida. Multijugador sin probar.

## Copias con los idiomas renombrados

Hay copias españolas cuyos `spa_*.ff` se llaman `eng_*.ff`. La campaña los
carga, pero los del multijugador van firmados con su nombre original y el juego
salía a los pocos segundos. `runtime/aw_localised_names.cpp` admite que
cambien las tres letras del idioma; el resumen y la firma se siguen
comprobando.

## Red

El multijugador empieza en red local. Jugar por internet se elige en Ajustes
y usa por defecto el servidor del proyecto original, `mw3.yassin.app`. Los
informes de rendimiento a ese servidor están desactivados.

## La imagen negra

Un dibujo cuyo pipeline se compila en segundo plano espera a la clave exacta
que pidió. El registro que se pasa a los hilos no llevaba el bit
`noAlphaTest`, así que el pipeline se construía con otra clave y el dibujo se
omitía para siempre. Solo ocurre sin *pipeline libraries*, como en Turnip con
una Adreno 610. Otros drivers sin esa extensión tendrían el mismo fallo.

## Compatibilidad de GPU

El renderizador necesita Vulkan 1.1 con *descriptor indexing*. No hay ningún
teléfono de la tabla para probarlo: es lo que dicen los drivers publicados,
no un resultado.

| GPU | Chips | Qué se espera |
|---|---|---|
| Mali Valhall (G57, G68, G77 y posteriores) | Helio G99, Dimensity, Exynos 1080 en adelante | Cumple los requisitos; sin probar |
| Xclipse | Exynos 2200, 2400 | Cumple los requisitos según su driver; sin probar |
| PowerVR serie B (BXM-8-256) | Dimensity 930 | Su driver publica `VK_EXT_descriptor_indexing`; límites y rendimiento sin comprobar |
| Mali Bifrost (G52, G76) | Helio G80 a G95, Exynos 9611, 9820 | No arranca: su driver no tiene la extensión |
| PowerVR Rogue (GE8320 y similares) | Helio G35, P35 | No arranca, salvo que un driver nuevo la añada |

Para las dos últimas filas hace falta un segundo camino en el renderizador,
con descriptores por dibujo. No está hecho.
