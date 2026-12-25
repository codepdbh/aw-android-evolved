# Estado del port

Cada línea dice qué se comprobó y cómo. Lo que no se ha probado, lo dice.

| Parte | Estado |
|---|---|
| Ejecutables del disco USA/Europa | Verificados por SHA-256 con `tools/check_aw_xex.py` |
| Recompilación (`setup/recomp_wsl.sh`) | Hecha: 207 y 204 archivos, 210 y 230 tablas, 415 errores conocidos en cada uno, las mismas cifras que el disco de referencia |
| Bibliotecas de campaña y multijugador (ARM64) | Compiladas con el NDK 28.2 |
| App propia (`com.androidevolved.aw`) | Compila y pasa sus pruebas unitarias |
| Launcher (dos columnas, comprobación de archivos, opciones) | Compilado; sin probar en un teléfono |
| Elegir la carpeta del juego y jugar desde ella sin copiarla | Compilado; sin probar en un teléfono |
| Controles táctiles con iconos y segundo gatillo | Compilados, con pruebas de solapamiento en tres tamaños de pantalla; sin probar en un teléfono |
| Redmi Note 8 (Snapdragon 665, Adreno 610) | Sin probar todavía. Su driver de fábrica (512.502) no tiene descriptor indexing: necesita Turnip |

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
