# Instalar AW Android Evolved

La app **no incluye el juego**. Lo prepara en tu teléfono a partir de tu propia copia de *Call of Duty: Advanced Warfare*
de Xbox 360. No pidas ni compartas los archivos del juego, ni el código que la app compila a partir de ellos.

## Qué necesitas

| | |
|---|---|
| Teléfono | Android 8.0 o posterior, de **64 bits** (arm64-v8a) |
| Memoria | 4 GB de RAM. Con menos no se ha probado |
| Chip gráfico | Vulkan 1.1 (ver la tabla de abajo) |
| Juego | Tus **dos discos** de Xbox 360, edición USA/Europa: el del juego y el de instalación. Valen las dos imágenes `.iso` o una carpeta con los archivos ya extraídos |
| Espacio | Lo que ocupe tu copia (unos 12 GB extraída) y 1 GB más mientras se compila |
| Internet | Solo la primera vez, para descargar las herramientas de compilación (unos 45 MB) |

### ¿Y los teléfonos de 32 bits?

No pueden ejecutarlo, y por eso no hay APK de 32 bits. El juego necesita 4 GB seguidos de direcciones de memoria, que es
todo lo que un proceso de 32 bits puede tener. Para saber cuál es el tuyo, una app como *CPU-Z* o *AIDA64* lo dice:
tiene que aparecer `arm64-v8a`.

### Chips gráficos

| GPU | Ejemplos | Estado |
|---|---|---|
| Adreno 610 | Snapdragon 665 (Redmi Note 8) | **Probado**, con Turnip y con el controlador del teléfono |
| Adreno 830 | Snapdragon 8 Elite (Galaxy S25 Ultra) | **Probado** desde la v0.2.1: el comienzo de la campaña |
| Otras Adreno 6xx, 7xx y 8xx | Otros Snapdragon | Sin probar |
| Mali Valhall (G57, G68, G77 y posteriores) | Helio G99, Dimensity | Sin probar |
| Xclipse | Exynos 2200, 2400 | Sin probar |
| PowerVR serie B | Dimensity 930 | Sin probar |
| Mali Bifrost (G51, G52, G71, G72, G76) | Helio G80 a G95, Exynos 9611, 9820, Kirin 980 | Sin probar. Debería arrancar desde la v0.2.2 |
| PowerVR Rogue (GE8320, GM9446) | Helio G35, P35, P95 | Sin probar. Debería arrancar desde la v0.2.2; son chips lentos |
| Adreno 5xx | Snapdragon 636, 660 | Sin probar. Debería arrancar desde la v0.2.2 |

«Debería arrancar» quiere decir que los datos publicados de su controlador cumplen lo que pide el juego, no que alguien
lo haya visto funcionar. Si lo pruebas en uno de esos teléfonos, cuéntalo en un *issue* con el registro que ofrece
«Compartir registro», funcione o no.

## Instalación

1. **Copia el juego al teléfono.** Pon en una misma carpeta, por ejemplo `AWEvolved`, las dos imágenes `.iso` o los
   archivos extraídos de los dos discos. Con archivos extraídos queda así:

   ```
   AWEvolved/
     game/     los archivos del disco del juego (default.xex, default_mp.xex…)
     dlc/      los dos paquetes del disco de instalación:
               41560914051BF3C0 y 4156091407406280
   ```

2. **Descarga el APK** `aw-android-evolved-…-arm64-v8a.apk` desde
   [Releases](https://github.com/codepdbh/aw-android-evolved/releases) y ábrelo. Si Android lo pide, permite instalar
   apps de esa fuente.
3. **Abre la app y elige la carpeta** del juego, o tus dos `.iso`. Concede el permiso de archivos si lo pide. El juego se
   lee desde ahí y no se copia: **no borres ni muevas esa carpeta**.
4. **Toca COMPILAR EL JUEGO.** La app descarga sus herramientas y Android pregunta si puede instalarlas: acepta. Suele
   tardar entre 3 y 15 minutos, y más en un teléfono lento. Conecta el cargador. Solo se hace una vez.
5. **Toca JUGAR.** La primera partida puede dar tirones mientras se preparan los efectos gráficos.

El paso 4 viene del proyecto original, que lo midió en otros teléfonos. En este port todavía no se ha probado: el
Redmi Note 8 usó código compilado en un PC. Si falla, abre un *issue* con el registro que ofrece «Compartir registro».

## Controles

Se juega con los botones de la pantalla o con un mando. El botón del lápiz abre el editor, donde puedes mover los
botones y cambiar su tamaño y transparencia.

El joystick derecho mueve la cámara. Su velocidad, su velocidad al apuntar con la mira y su curva se cambian en Ajustes o
en el menú de la partida.

## Si algo falla

- **La app dice que el disco no es compatible:** solo admite la edición USA/Europa del disco original.
- **No arranca o se ve ruido en un Snapdragon:** instala la última versión. Si sigue igual, cambia de controlador en
  «Controlador gráfico». En el Galaxy S25 Ultra usa Turnip: con el del teléfono el juego se cierra.
- **Va lento:** cierra otras apps y espera unos minutos de juego; los primeros son los peores.
- **El multijugador no encuentra a nadie:** empieza en red local. Internet se activa en Ajustes, usa el servidor del
  proyecto original y no se ha probado en este port.

Qué se ha probado y con qué resultados: [EVOLVED-PROGRESS.md](EVOLVED-PROGRESS.md).
