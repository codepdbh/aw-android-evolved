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
| Controles táctiles con iconos | Se muestran y responden en el juego. El editor de posición, tamaño y transparencia y la cámara con el joystick derecho están compilados; sin comprobar en el teléfono |
| Imagen en la partida | Correcta. Antes salía negra: ver abajo |
| Redmi Note 8 (Snapdragon 665, Adreno 610) | Arranca y se juega con Turnip (su driver de fábrica, 512.502, no tiene *descriptor indexing*). **Todavía no llega a 30 fps** en la escena medida |

## Rendimiento en el Redmi Note 8

Cápsula del comienzo de Seúl, 25 de diciembre de 2026. La escena 3D se dibuja
al 58 % de 832x480 en todas las filas.

| Configuración | fps | GPU por fotograma |
|---|---|---|
| Sin los ahorros de abajo | 16-17 | 60 ms |
| `MW2_VIEW_CULL`, `MW2_POST_SCENE`, `MW2_CHIP_CUTS`, `MW2_POST=light`, `MW2_LOD_BIAS=4` | 22-24 | 38-45 ms |
| Lo mismo dibujando directo a memoria (`TU_DEBUG=sysmem`) | 24-26 | 36-42 ms |

Los 30-38 fps medidos antes del arreglo de la imagen negra no valen: faltaba
la mayor parte de la escena.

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
