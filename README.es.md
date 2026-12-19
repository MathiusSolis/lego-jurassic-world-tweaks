# lego-jurassic-world-tweaks

> **Hecho con IA.** Todo lo técnico de este repositorio lo hizo Claude, el asistente de IA de Anthropic: la
> ingeniería inversa, el código y la documentación. Trabajamos juntos sobre el juego en vivo: yo probé cada paso y
> decidí cómo tenía que quedar, y el resultado es el que buscaba. No revisé el código en detalle; soy programador,
> pero no especialista en bajo nivel/x86 ni en modding de juegos. Por eso dejé aquí todo lo necesario para comprobar,
> recompilar o mejorar el trabajo, por si alguien con esa experiencia quiere revisarlo o llevarlo más lejos. Ver
> [docs/RESEARCH.md](docs/RESEARCH.md) (en inglés).

[English](README.md) · **Español**

**lego-jurassic-world-tweaks** es un mod para **LEGO Jurassic World** (PC, versión de Steam, el ejecutable de 64 bits
con DirectX 11, `LEGOJurassicWorld_DX11.exe`). Por ahora quita los **tirones al pasar de una zona a otra en el hub**.

Es el comienzo del mod: más adelante se sumarán otras mejoras, como corregir los pocos detalles que fallan en
pantallas panorámicas.

## Qué corrige

### Tirones (stuttering)

> [!NOTE]
> **Los tirones no tienen que ver con la tasa de FPS en sí**, sino con cómo trabaja el juego por dentro: su limitador
> de FPS baja el objetivo mientras se carga algo. Eso es lo que corrige el mod. En este juego la caída es a 60 FPS,
> así que jugando a 60 no se nota; por encima de eso ocurre a cualquier tasa, sea 75, 200 o 400, y mientras más alta,
> más se nota.
>
> Probado entre 60 y 120 FPS. A tasas mayores debería funcionar igual, siempre que el juego las soporte: no conocemos
> un límite documentado, y si alguna tasa muy alta da problemas, dependerá del juego y no de esta corrección.

#### Tirones al cambiar de zona en el hub

Cada vez que cruzas de una zona del hub a otra, el juego carga la zona nueva en segundo plano. El problema está en el
limitador de FPS del propio juego: **mientras se está cargando algo, limita el juego a 60 FPS**. Así que, si juegas
por encima de eso, en cada cruce el juego cae a 60 durante unos segundos y luego vuelve a subir. Eso se siente como un
tirón, y mientras más alta sea tu tasa de FPS, más se nota: a 120, por ejemplo, cae a la mitad.

lego-jurassic-world-tweaks hace que el limitador ya no cambie su objetivo durante las cargas. La carga sigue igual;
solo que el juego ya no se frena mientras tanto.

Probado en el hub a 120 FPS: los cruces entre zonas son fluidos.

## Consejo para Linux / Steam Deck: tirones de una sola vez

En Linux, Proton traduce DirectX 11 a Vulkan (con DXVK), y la primera vez que aparece un efecto o material nuevo hay
que compilarlo. Eso puede provocar algún tirón suelto, de una sola vez: después queda guardado y no se repite al
volver a pasar por el mismo sitio. No es un fallo del juego ni algo que el mod pueda corregir (en Windows
prácticamente no ocurre), pero se puede reducir casi del todo:

- En Steam, activa **Ajustes → Descargas → Precompilación de sombreadores** y permite procesar los sombreadores de
  Vulkan en segundo plano.
- Con una tarjeta **NVIDIA**, añade esto a las opciones de lanzamiento para que el driver no borre lo que ya compiló:
  ```
  __GL_SHADER_DISK_CACHE_SKIP_CLEANUP=1 %command%
  ```

## Pantallas panorámicas

El juego ya se ve bien en pantallas panorámicas, salvo uno o dos detalles mínimos que se descuadran, y alguna cosa
más en formatos ultrapanorámicos. Por ahora el mod no toca nada de esto; está previsto corregirlo más adelante.

## Próximamente

- Corregir los detalles que fallan en pantallas panorámicas y ultrapanorámicas.
- Un ajuste del **campo de visión (FOV)** de la cámara. En pantallas muy panorámicas el juego puede sentirse como
  con zoom; el ajuste de FOV aleja un poco la cámara para que veas más a tu alrededor.

## Versiones de las tiendas

Solo está probado con la versión de **Steam**. Las versiones de otras tiendas no se han probado.

Aun así, el mod **no usa posiciones fijas del ejecutable**: al arrancar busca el código que tiene que corregir por su
forma (su "huella" de bytes) y lo parchea esté donde esté. Si la huella no aparece, no toca nada y el registro lo
indica. Por eso debería funcionar con cualquier otra versión (de otra tienda o de otra actualización), siempre que el
código que corrige sea el mismo.

Si no es así, el código está abierto: las direcciones y cómo se encontró cada una están en
[docs/RESEARCH.md](docs/RESEARCH.md) (en inglés), así que se puede adaptar, a mano o con ayuda de una IA.

## Instalación

Por ahora no hay releases para descargar: hay que compilarlo (ver
[Compilar desde el código fuente](#compilar-desde-el-código-fuente)). Más adelante se publicarán releases listas para
usar.

Requisitos:
- La versión de **Steam** de LEGO Jurassic World, usando el ejecutable de DirectX 11 (`LEGOJurassicWorld_DX11.exe`, el
  que Steam abre por defecto).
- Un cargador de ASI: [Ultimate ASI Loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader), compilación **x64**
  (el juego es de 64 bits), con el nombre **`dinput8.dll`** (el juego carga DirectInput 8).

Pasos:
1. Copia `dinput8.dll`, `LegoJurassicWorldTweaks.asi` y `LegoJurassicWorldTweaks.ini` a la carpeta del juego, junto a
   `LEGOJurassicWorld_DX11.exe`.
2. **Linux / Steam Deck (Proton):** Wine solo usa un `dinput8.dll` propio si se lo indicas. Añade esto a las
   opciones de lanzamiento del juego en Steam:
   ```
   WINEDLLOVERRIDES="dinput8=n,b" %command%
   ```
3. Inicia el juego. Junto al `.asi` aparece `LegoJurassicWorldTweaks.log`, por ejemplo:
   ```
   LegoJurassicWorldTweaks 0.1
   Stutter fix: on (frame limiter found at exe+0x2C59B0)
   ```

Para desinstalarlo, borra `LegoJurassicWorldTweaks.asi`.

## Configuración (`LegoJurassicWorldTweaks.ini`)

```ini
[LegoJurassicWorldTweaks]
FixStutter = on
```

| Clave | Significado |
|---|---|
| `FixStutter` | `on` (por defecto): sin tirones al cambiar de zona en el hub, porque el juego ya no cae a 60 FPS mientras carga. `off`: como el juego original. |

## Compilar desde el código fuente

En Arch / CachyOS:

```sh
sudo pacman -S mingw-w64-gcc
make          # genera LegoJurassicWorldTweaks.asi
```

En otros sistemas sirve cualquier toolchain MinGW-w64 de 64 bits (`x86_64-w64-mingw32-gcc`).

## Cómo funciona (versión corta)

- Los `.asi` son DLL de Windows normales con otra extensión. El juego carga el cargador de ASI (`dinput8.dll`) como
  si fuera DirectInput, y el cargador carga todos los `.asi` de la carpeta.
- En el limitador, el salto que se salta la regla de carga pasa a ser incondicional (un byte, `75` → `EB`). En el exe
  de Steam está en `exe+0x2C59C6`.

La historia completa está en [docs/RESEARCH.md](docs/RESEARCH.md) (en inglés).

## Errores y colaboración

Si encuentras un error, algo que no funciona bien o un problema nuevo del juego, por ejemplo a tasas de FPS altas, abre
un [issue](https://github.com/MathiusSolis/lego-jurassic-world-tweaks/issues) en este repositorio. Ayuda mucho que indiques:
- en qué nivel y en qué momento ocurre;
- a cuántos FPS juegas, y si es en Windows o Linux;
- si también pasa sin el mod;
- el archivo de registro del mod (`LegoJurassicWorldTweaks.log`).

Si quieres corregirlo tú, las pull requests son bienvenidas. La idea es reunir las mejoras aquí, para que les sirvan a
todos.

## Relacionado

El mismo tipo de correcciones para otros juegos LEGO:
- LEGO Star Wars (2005): [lsw-tweaks](https://github.com/MathiusSolis/lsw-tweaks).
- LEGO Star Wars II: [trilogy-tweaks](https://github.com/MathiusSolis/trilogy-tweaks).
- LEGO Star Wars: The Complete Saga: [complete-tweaks](https://github.com/MathiusSolis/complete-tweaks).
- LEGO Pirates of the Caribbean: [pirates-tweaks](https://github.com/MathiusSolis/pirates-tweaks).
- LEGO Indiana Jones: The Original Adventures: [indy-tweaks](https://github.com/MathiusSolis/indy-tweaks).
- LEGO Indiana Jones 2: The Adventure Continues: [indy-adventures-tweaks](https://github.com/MathiusSolis/indy-adventures-tweaks).
- LEGO Batman 2: DC Super Heroes: [lego-batman2-tweaks](https://github.com/MathiusSolis/lego-batman2-tweaks).
- The LEGO Movie Videogame: [lego-movie-tweaks](https://github.com/MathiusSolis/lego-movie-tweaks).
- LEGO Marvel's Avengers: [lego-marvel-avengers-tweaks](https://github.com/MathiusSolis/lego-marvel-avengers-tweaks).
- LEGO Marvel Super Heroes: [lego-marvel-super-heroes-tweaks](https://github.com/MathiusSolis/lego-marvel-super-heroes-tweaks).
- LEGO Harry Potter: Years 5-7: [lego-harry-potter-years-5-7-tweaks](https://github.com/MathiusSolis/lego-harry-potter-years-5-7-tweaks).
- LEGO Harry Potter Collection: [lego-harry-potter-collection-tweaks](https://github.com/MathiusSolis/lego-harry-potter-collection-tweaks).

## Créditos

- [Ultimate ASI Loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader), de ThirteenAG.
- Herramientas: Linux `perf`, GNU binutils / MinGW-w64.

## Licencia

GPL-3.0-only, ver [LICENSE](LICENSE). LEGO, Jurassic World y el juego pertenecen a sus respectivos dueños. Este
repositorio no contiene archivos del juego.
