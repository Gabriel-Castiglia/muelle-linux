<p align="center"><img src="assets/app-icon/256.png" width="128" alt="Muelle"></p>

<h1 align="center">Muelle para Linux</h1>
<p align="center"><b>Un dock, flotante como el de la Mac o fijo como el de Ubuntu.</b></p>

<p align="center"><a href="README.md">English</a> · <b>Español</b> · <a href="README.ja.md">日本語</a></p>

<p align="center"><img src="docs/images/dock_es.png" width="720" alt="El dock en el borde superior de la pantalla"></p>

Gabriel Castiglia · 16 de diciembre de 2026 · versión 2.6.8 · GPL-2.0-only

> **Hecho para Linux de 64 bits (x86-64) con GTK 4.14 o posterior**: Debian 13, Ubuntu 24.04, Linux Mint 22 o más
> nuevos; probado en Linux Mint 22.3 y Debian 13. Escritorios en X11 (probado en Cinnamon, KDE Plasma 6 y Xfce 4.20),
> y escritorios Wayland que dejan a los programas poner un dock (el protocolo layer-shell: KDE Plasma, sway, labwc,
> Hyprland y otros; probado solo en sway).

Muelle es un dock de aplicaciones escrito en C con GTK 4. Puede ser un dock flotante que amplía los iconos al pasar
el puntero, al estilo de macOS, o un panel fijo de borde a borde, al estilo de Ubuntu. Su interfaz está en inglés,
español y japonés; arranca en el idioma del escritorio si es español o japonés, y en inglés si no, y se puede cambiar
en cualquier momento. Puede ser claro, oscuro o seguir al escritorio, en uno de doce colores. Varios accesos pueden
compartir un icono como pila, cada pantalla puede tener sus propios iconos y las versiones nuevas se instalan solas.
«Muelle» es el lugar donde amarran los barcos; en inglés, «dock». Versión para Windows:
[github.com/Gabriel-Castiglia/muelle](https://github.com/Gabriel-Castiglia/muelle).

## Descarga e instalación

- **Paquete Debian:** `muelle_<versión>_amd64.deb` desde [Releases](https://github.com/Gabriel-Castiglia/muelle-linux/releases/latest).
  Ábrelo con el instalador de programas de tu escritorio, o:

  ```sh
  sudo apt install ./muelle_2.6.8_amd64.deb
  ```

  Muelle aparece en el menú de aplicaciones (Accesorios) y como el comando `muelle`. Su entrada del menú también
  ofrece **Configuración**.
- **Iniciarlo con la sesión:** Configuración → Comportamiento → «Iniciar Muelle al iniciar sesión» (agrega Muelle a
  `~/.config/autostart`, que leen todos los escritorios).
- **Desinstalar:** `sudo apt remove muelle`. Tu configuración (`~/.config/muelle`) y el registro
  (`~/.local/state/muelle`) quedan; borra esas carpetas para quitarlos también, y
  `~/.config/autostart/io.github.gabriel_castiglia.Muelle.desktop` si Muelle se iniciaba con la sesión.
- **Otras distribuciones:** [compílalo desde el código](https://github.com/Gabriel-Castiglia/muelle-linux/blob/main/README.es.md#compilación)
  y `sudo make install`. Una copia instalada así no se actualiza sola: hay que compilar la versión nueva.
- **Guías de usuario** (PDF; Word en [`docs/`](docs)): [English](docs/muelle_guide_en.pdf) ·
  [Español](docs/muelle_guide_es.pdf) · [日本語](docs/muelle_guide_ja.pdf). El paquete las instala en
  `/usr/share/doc/muelle`.

Tu escritorio puede tener ya un panel en un borde (el de Cinnamon está abajo): pon Muelle en otro borde en
Configuración → Ubicación, para que no se superpongan.

## Uso del dock

- Un clic en un icono abre la aplicación o, si ya está abierta, trae su ventana al frente; con varias ventanas, cada
  clic trae la siguiente. Un clic sobre la única ventana que ya está al frente la minimiza. Mayús+clic o un clic con
  la rueda abre una ventana nueva.
- El icono rebota mientras la aplicación arranca, y un punto junto al icono marca una aplicación abierta.
- Un icono sigue a su app: cuando la app se instala, se actualiza o se desinstala, o cambia el tema de iconos del
  escritorio, el dock muestra la imagen nueva al instante.
- Las aplicaciones abiertas que no están en el dock aparecen al final y se van al cerrarse. «Fijar al dock» en su
  menú, o arrastrarlas entre las demás, las deja.
- Las aplicaciones se agregan con «Agregar aplicación…» en el menú del dock (una lista de las aplicaciones de los
  menús, con un buscador; «Otro archivo…» toma cualquier programa o archivo), desde Configuración, o soltando sobre
  el dock un archivo `.desktop` (desde el menú de aplicaciones o un gestor de archivos), un programa o cualquier otro
  archivo, que entonces se abre con su aplicación de siempre.
- Los iconos se reordenan arrastrándolos a lo largo del dock y se quitan arrastrándolos fuera. «Bloquear dock» impide
  las dos cosas, y también fijar, liberar y renombrar desde el menú, para evitar cambios por accidente. En
  Configuración → Aplicaciones del dock, los botones que cambiarían los iconos (Agregar…, Nueva pila…, Editar pila…,
  Quitar, Subir y Bajar) también se atenúan, y su ayuda dice por qué; vuelven en cuanto se quita el bloqueo, desde
  el menú del dock o desde Configuración, aunque la ventana esté abierta.
- Una pila es un icono que guarda varios accesos: un clic los despliega a su lado. Ver [Pilas](#pilas).
- Un dock vacío muestra un hueco «+» («Arrastra aquí tus apps»): suelta apps en él, o haz clic para elegirlas.
- Cuando los iconos no caben en una pantalla, se achican solo en esa pantalla.
- Con una aplicación a pantalla completa al frente (un video, un juego) el dock se oculta del todo, también del
  puntero en el borde, y vuelve cuando la aplicación sale de pantalla completa.
- El dock nunca toma el teclado, así que lo que escribes va siempre a la app del frente; solo lo toma mientras uno de
  sus menús está abierto, y lo devuelve al cerrarse.

| Acción | Resultado |
|---|---|
| Clic | Abre la app, trae su ventana al frente o muestra la siguiente; minimiza la única ventana del frente. |
| Mayús+clic, o clic con la rueda | Abre una ventana nueva de la app. |
| Clic derecho | El menú del icono, o el del dock en una parte vacía. |
| Arrastrar por el dock / fuera de él | Reordena el icono / lo quita (no con «Bloquear dock»). |
| Soltar un `.desktop`, un programa o un archivo | Lo agrega en ese lugar. |

El clic derecho en un icono abre su menú, encabezado con el nombre de la app:

- Una app fijada: Abrir otra ventana (o Abrir, cuando la app está cerrada), Renombrar…, Liberar del dock y Más (Abrir
  ubicación del archivo y, cuando el dock tiene pilas, Mover a la pila).
- Una app abierta que no está fijada: Abrir otra ventana, Fijar al dock y Más (Abrir ubicación del archivo).
- Una pila: Abrir la pila, Editar pila… y Liberar del dock.

Después vienen Bloquear dock (con una marca mientras está activo), Configuración… y Salir de Muelle. Finalizar tarea va
al final y aparte, solo mientras la app está abierta; termina la app al instante, sin preguntar, así que se pierde lo
que no esté guardado en ella (en Wayland, donde ningún programa puede terminar a otro, en cambio les pide a sus
ventanas que se cierren). El clic derecho en una parte vacía del dock ofrece Agregar aplicación…, Nueva pila…,
Bloquear dock, Configuración… y Salir de Muelle. Con «Bloquear dock» activo, las líneas que cambiarían los iconos se
atenúan. Todo lo demás (estilo, idioma, apariencia, actualizaciones, Acerca de) está en Configuración.
Cerrar el dock desde afuera (Alt+F4, o Cerrar en una lista de ventanas) también sale de Muelle, como Salir de Muelle.

<p align="center"><img src="docs/images/menu_es.png" width="560" alt="El menú de un icono"></p>

Renombrar… pide el nombre que se muestra bajo el puntero; un nombre vacío vuelve al nombre propio de la aplicación.
Abrir ubicación del archivo muestra en el gestor de archivos, seleccionado, el programa que ejecuta la entrada (o la
entrada misma).

## Pilas

Una pila guarda varios accesos bajo un icono, como las pilas del dock de la Mac. Un clic la despliega junto al icono,
cada acceso con su propio icono; un clic en uno lo abre, o trae su ventana al frente si ya está abierto. «Editar
pila…» al final abre el editor de pilas. Una pila sin accesos dice «La pila está vacía».

<p align="center"><img src="docs/images/stack_es.png" width="560" alt="Una pila abierta"></p>

- «Nueva pila…» en el menú del dock, o en Configuración → Aplicaciones del dock, crea una.
- En el editor: el nombre de la pila; su icono, una imagen propia («Elegir icono…»: un PNG, SVG, ICO u otra imagen)
  o «Icono automático», sus primeros cuatro accesos en cuadrícula; y sus accesos, con Agregar…, Quitar, Subir y
  Bajar. Nada cambia en el dock hasta «Guardar». Si la pila salió del dock mientras se editaba (se quitó, o se cambió
  «Cada pantalla con sus propios iconos»), «Guardar» lo dice y no cambia nada.
- Hay un solo editor abierto a la vez. Elegir «Editar pila…» para la pila que ya se está editando trae su editor al
  frente. Si el editor abierto tiene cambios sin guardar, editar otra pila primero pregunta si descartarlos. Cancelar,
  Esc o cerrar la ventana los descartan.

<p align="center"><img src="docs/images/stack_editor_es.png" width="400" alt="El editor de pilas"></p>

- «Mover a la pila» en el menú de un icono pone ese icono al final de una pila, salvo que la pila ya lo tenga. Si el
  editor de esa pila está abierto, el acceso aparece también ahí.
- Una pila se mueve y se quita como cualquier otro icono. Una app abierta que está en una pila no vuelve a aparecer al
  final del dock.

## Cada pantalla con sus propios iconos

Con el dock en todas las pantallas, cada copia muestra por defecto los mismos iconos. Configuración → Ubicación →
«Cada pantalla con sus propios iconos» le da a cada pantalla su propia lista. Una pantalla que se ve por primera vez
empieza con una copia de los iconos comunes, y desde ahí sus iconos se agregan, quitan y reordenan en su propio dock,
o en Configuración → Aplicaciones del dock, que entonces tiene una lista «Iconos de» para elegir la pantalla.

Muelle reconoce una pantalla por su fabricante, su modelo y el conector donde está enchufada (HDMI-1, DP-2…), así que
conserva sus iconos después de reiniciar o cuando las pantallas cambian de orden; si el escritorio no da fabricante ni
modelo, por el conector y la resolución. Cuando una pantalla se desconecta, sus iconos se guardan en la configuración
y vuelven cuando se conecta de nuevo. Desactivar la opción vuelve a los iconos comunes, y los de cada pantalla se
guardan para la próxima vez.

## Configuración

Clic derecho en el dock → Configuración…. Cada cambio se aplica al instante. `muelle --settings` abre la ventana de
configuración (en el Muelle que ya está abierto, si lo hay).

<p align="center"><img src="docs/images/settings_es.png" width="480" alt="La ventana de configuración"></p>

| Grupo | Opciones |
|---|---|
| Estilo | Dock flotante (estilo Mac), iconos centrados que se amplían al pasar el puntero, o panel fijo (estilo Ubuntu), una barra de borde a borde con los iconos al inicio; opacidad del panel (0 a 100 %, solo panel fijo). |
| Ubicación | Borde de la pantalla (izquierda, derecha, arriba o abajo); mostrar el dock solo en la pantalla principal, en todas (una copia en cada una) o en una pantalla concreta; cada pantalla con sus propios iconos. |
| Comportamiento | Reservar su franja de pantalla (las ventanas maximizadas no lo tapan; no mientras el dock se oculta solo); ocultar automáticamente (aparece al llevar el puntero al borde); mostrar también las apps abiertas que no están fijadas; bloquear el dock; iniciar Muelle al iniciar sesión; buscar versiones nuevas una vez al día. |
| Apariencia | Como el escritorio, claro u oscuro; uno de doce colores (también con el teclado: Tab llega a los colores, las flechas se mueven entre ellos y Espacio elige uno). |
| Iconos | Tamaño (24 a 96 px); ampliación al pasar el puntero, desde ninguna hasta el doble; fondo del dock flotante, vidrio sutil o transparente (la ampliación y el fondo valen solo para el dock flotante). |
| Language / Idioma / 言語 | Idioma de la interfaz: English, Español o 日本語. |
| Aplicaciones del dock | La lista de aplicaciones fijadas y pilas, con Agregar…, Nueva pila…, Editar pila… (o doble clic), Quitar, Subir y Bajar; con iconos propios por pantalla, «Iconos de:» elige la pantalla cuya lista se muestra. Con «Bloquear dock» activo, todos los botones se atenúan y el doble clic no abre el editor de pilas. |

Al pie de la ventana, «Abrir carpeta de configuración» muestra `~/.config/muelle` en el gestor de archivos, «Acerca
de…» abre Acerca de Muelle y «Cerrar» cierra la ventana (también Esc). Las opciones que no valen para el estilo
elegido se atenúan.

<p align="center"><img src="docs/images/settings_locked_es.png" width="480" alt="Aplicaciones del dock con el dock bloqueado"></p>

## Apariencia

Muelle puede ser claro, oscuro o seguir la elección del escritorio (a través del portal de configuración que ofrecen
GNOME, KDE, Cinnamon y los demás escritorios; probado en Cinnamon), y cambia al instante cuando el escritorio cambia.
El dock flotante se vuelve vidrio esmerilado claro u oscuro, y las ventanas de configuración, Acerca de y
actualización lo siguen. La apariencia se elige en Configuración → Apariencia.

<p align="center"><img src="docs/images/dock_dark_es.png" width="720" alt="El dock, oscuro"></p>

<p align="center"><img src="docs/images/settings_dark_es.png" width="480" alt="La ventana de configuración, oscura"></p>

Hay doce colores: Azul (el predeterminado), Dorado, Morado, Celeste, Naranja, Rojo, Amarillo, Verde, Verde azulado,
Rosa, Negro y Blanco. El elegido colorea el punto de las apps abiertas, los interruptores, deslizadores y elementos
seleccionados, y el icono de las ventanas de Muelle: el barco navega sobre un mosaico de ese color. El icono del menú
de aplicaciones queda azul.

## Teclado y lectores de pantalla

Las ventanas de configuración, editor de pilas, Acerca de y actualización se pueden usar solo con el teclado: Tab y
Mayús+Tab se mueven entre los controles, y el control que tiene el foco lo muestra con un anillo del color de acento.
En Configuración → Apariencia, Tab llega a los doce colores como un grupo, las flechas se mueven entre ellos y
Espacio elige uno.

A los lectores de pantalla que usan el servicio de accesibilidad del escritorio (AT-SPI, como Orca), Muelle les
presenta el dock como una barra de herramientas llamada Muelle con un botón por icono: cada botón tiene el nombre de
su app o pila y dice si la app está abierta o cuántos accesos tiene la pila. Todavía no se probó con un lector de
pantalla.

## Versiones nuevas

Una vez al día, Muelle le pregunta a GitHub por su última versión; «Buscar actualizaciones», en Acerca de Muelle
(Configuración → Acerca de…), pregunta en cualquier momento. Si hay una versión más nueva, una ventana pequeña hace
una sola pregunta: Actualizar ahora, Ver novedades (la página de la versión) o Más tarde. Una versión sin un paquete firmado para
esta computadora ofrece solo Ver novedades y Más tarde: su paquete se descarga entonces a mano desde su página. Lo
mismo hace un Muelle que no se instaló con el paquete Debian (compilado desde el código, por ejemplo), al que el
paquete no reemplazaría. La búsqueda diaria cuenta solo si llega a GitHub: sin red se vuelve a intentar una hora
después. Mientras hay una aplicación a pantalla completa al frente, espera.

<p align="center"><img src="docs/images/about_es.png" width="380" alt="Acerca de Muelle, con Buscar actualizaciones"></p>

Después de «Actualizar ahora» todo pasa solo:

1. Se descarga el paquete de la versión (`muelle_<versión>_amd64.deb`) con su firma (`.deb.sigv2`), hecha con una de
   las dos claves del autor; Muelle trae la parte pública de las dos. La firma cubre el programa, la versión y el
   SHA-256 del paquete, así que también se rechaza un paquete de otro programa o de otra versión, aunque lo haya firmado
   el autor. Un paquete sin firma válida se borra y nunca se instala; igual se puede descargar a mano desde la página de
   la versión.
2. `pkexec` pide la contraseña de administrador, como cualquier instalación, y ejecuta como administrador el
   instalador de Muelle: copia el paquete a una carpeta nueva en `/var/cache` en la que solo el administrador puede
   escribir, comprueba otra vez la firma sobre esa copia (y que sea el paquete de Muelle de esa versión) e instala esa
   copia con `apt-get`. Un paquete cambiado después de la descarga, aunque sea mientras se pedía la contraseña, se
   rechaza.
3. Muelle se cierra, se abre la versión nueva, con los mismos argumentos, y dice que se actualizó.

Si algo falla, no se instala nada: Muelle sigue y dice qué pasó (por ejemplo, cuando no se da la contraseña de
administrador). Las consultas no llevan más que el nombre del programa y su versión. La búsqueda diaria se desactiva
en Configuración → Comportamiento.

<p align="center"><img src="docs/images/update_es.png" width="380" alt="La pregunta por una versión nueva"></p>

## Wayland y X11

En **X11** (Cinnamon, MATE, Xfce, KDE Plasma en X11 y otros; probado en Cinnamon, KDE Plasma 6 y Xfce 4.20), Muelle
le dice al gestor de ventanas que es un dock, como hace toda barra de tareas: queda en todos los espacios de trabajo,
nunca toma el teclado y puede reservar su franja de pantalla. Ve las ventanas de todas las aplicaciones a través del
gestor de ventanas. Finalizar tarea termina el proceso de la app cuando la ventana dice cuál es, en esta computadora;
una ventana que viene de otra computadora (`ssh -X`), o que no lo dice, se cierra en su lugar.

En **Wayland**, un programa solo puede ubicarse en un borde de la pantalla donde el escritorio ofrece el protocolo
layer-shell (KDE Plasma, sway, labwc, Hyprland, Wayfire y otros; probado en sway). Las ventanas abiertas de las demás
aplicaciones se ven donde el escritorio ofrece también el protocolo wlr-foreign-toplevel (sway, labwc, Hyprland,
Wayfire; probado en sway); en los demás, el dock abre aplicaciones pero no muestra puntos. En un escritorio Wayland
sin layer-shell (GNOME, Weston), Muelle necesita XWayland: a través de él ve solo las ventanas de las aplicaciones
que también funcionan a través de XWayland (todavía sin probar); sin él, Muelle avisa que ese escritorio no admite un
dock (probado en Weston).

## Archivos

| Qué | Dónde |
|---|---|
| Programa instalado | `/usr/bin/muelle`; los iconos de las ventanas en sus colores en `/usr/share/muelle`; el instalador de actualizaciones en `/usr/libexec/muelle` |
| Configuración | `~/.config/muelle/config.json` (se puede borrar para empezar de cero); la versión anterior al último guardado en `config.previous.json` |
| Configuración que no se pudo leer | Un icono o un ajuste que esta versión no puede leer se descarta solo, nunca la lista entera: lo descartado va a `config.dropped-<fecha>.json` y el archivo entero tal como estaba a `config.partial-<fecha>.json`. Un `config.json` que no se puede leer en absoluto se guarda aparte del mismo modo y se lee `config.previous.json` en su lugar; solo si ese tampoco se puede leer, Muelle empieza con los ajustes habituales del primer inicio. Si `config.json` está pero no se puede abrir (sin permiso, un error de disco), se deja como está hasta que se cambia algún ajuste, y entonces se guarda aparte |
| Copias de la configuración | La configuración tal como estaba antes de que otra versión la leyera por primera vez, como `config.before-<versión>.json` |
| Inicio con la sesión | `~/.config/autostart/io.github.gabriel_castiglia.Muelle.desktop`, mientras esa opción está activa |
| Registro de errores, si algo falla | `~/.local/state/muelle/muelle.log`, de menos de 512 KB (la parte anterior en `muelle.old.log`) |
| Actualización en curso | La descarga en una carpeta privada en `/tmp`, y la copia del paquete del administrador en una carpeta nueva en `/var/cache`; las dos se borran al terminar, salga bien o mal; la versión que se instala, en `~/.config/muelle/update-pending.txt` |

## Solución de problemas

| Problema | Qué hacer |
|---|---|
| El dock no se ve | Una app a pantalla completa al frente lo oculta; con «Ocultar automáticamente» aparece al llevar el puntero al borde; revisa Configuración → Ubicación → «Mostrar el dock en:». Abrir Muelle otra vez mientras está abierto no hace nada: hay un solo dock. |
| El dock tiene fondo negro | El dock flotante necesita un escritorio que dibuje ventanas transparentes (un compositor); todos los escritorios habituales lo tienen. Si no, elige el panel fijo. |
| Una app no se abre | Muelle dice «No se pudo abrir» con el motivo. Si la aplicación se desinstaló, quita su icono y vuelve a agregarla. |
| Una app abierta no tiene punto | Su ventana no dice a qué aplicación pertenece de una forma que Muelle reconozca; fíjala desde su propio icono al final del dock. En Wayland, ver [Wayland y X11](#wayland-y-x11). |
| La configuración se ve mal | Sal de Muelle y borra `~/.config/muelle/config.json` para empezar de cero, o renombra `config.previous.json` a `config.json` para volver un guardado atrás («Abrir carpeta de configuración» en Configuración abre la carpeta). |
| Falló una actualización | Muelle lo dice y queda en su versión. El paquete siempre se puede descargar desde la [página de la versión](https://github.com/Gabriel-Castiglia/muelle-linux/releases/latest) e instalar a mano. |
| Falla otra cosa | El detalle está en `~/.local/state/muelle/muelle.log`. |

<!-- end of the user guide -->

## Notas técnicas

En X11, Muelle usa lo que publica el gestor de ventanas (EWMH: `_NET_CLIENT_LIST`, `_NET_ACTIVE_WINDOW`,
`_NET_WM_STATE`) para seguir las ventanas, y marca las suyas como `_NET_WM_WINDOW_TYPE_DOCK` con
`_NET_WM_STRUT_PARTIAL`, sin foco de entrada y sin `WM_TAKE_FOCUS`, como hace
[Plank](https://github.com/zquestz/plank-reloaded). Una ventana pertenece a un icono cuando su clase (`WM_CLASS`), su
programa (por su proceso) o su `app_id` de Wayland coinciden con el id de la entrada, la clase que declara
(`StartupWMClass`) o el programa que ejecuta. Todo lo que queda fuera de la barra deja pasar el puntero (una región de
entrada), así que la parte transparente del dock nunca tapa las ventanas de atrás.

En Wayland, [gtk4-layer-shell](https://github.com/wmww/gtk4-layer-shell) va compilado dentro del programa
(`vendor/gtk4-layer-shell`, versión 1.0.4), porque Ubuntu 24.04 y Linux Mint 22 no lo empaquetan (Debian 13 sí, en la
misma versión), así un solo paquete sirve para todos; el protocolo wlr-foreign-toplevel (`vendor/wlr-protocols`) da
las ventanas abiertas.

## Compilación

```sh
sudo apt install build-essential pkg-config libgtk-4-dev libjson-glib-dev libsoup-3.0-dev libgnutls28-dev \
                 libwayland-dev wayland-protocols libx11-dev libxext-dev libxrandr-dev
make                # build/bin/muelle, con sus imágenes en build/share/muelle y el instalador de actualizaciones
                    # en build/libexec/muelle; corre desde ahí
make check          # la autoprueba y la auditoría del código (xvfb-run make check suma una ventana del dock);
                    # compila una copia propia del instalador en build/test, que nunca se instala
make deb            # out/muelle_<versión>_amd64.deb
sudo make install   # o esto, en /usr/local (PREFIX=... para cambiarlo)
```

La versión se escribe solo en `src/version.h`; el programa, el paquete, la página man y las guías la leen de ahí.
`make check` necesita además `python3`. `make shots` toma las capturas: las ventanas en una pantalla virtual, el dock
en el escritorio que indica `DISPLAY` (`sudo apt install xvfb xdotool imagemagick x11-utils`); `make guides` escribe
las guías de usuario (`python3-docx` y LibreOffice); `tools/check_wayland.sh` necesita `sway`.

Cada versión publicada lleva el paquete y dos firmas de él, porque las actualizaciones las buscan con estos nombres.
Las dos son ECDSA P-256 con SHA-256, como texto base64 de r||s (64 bytes):

- `muelle_<versión>_amd64.deb.sigv2`, la que comprueba Muelle: la firma de la línea
  `muelle-linux <versión> <sha256>`, en UTF-8, con un espacio entre sus partes y sin salto de línea final. `<versión>`
  es la etiqueta de la versión publicada sin la `v`, y `<sha256>`, el hash del paquete en hexadecimal y minúsculas. Una
  versión sin ella solo se ofrece como página.
- `muelle_<versión>_amd64.deb.sig`, la firma de los bytes del paquete, para Muelle 2.6.6 y anteriores.

Hecho para Debian 13, Ubuntu 24.04, Linux Mint 22 o más nuevos; probado en Linux Mint 22.3 (kernel 6.8), GCC 13.3,
GTK 4.14.5, en el escritorio Cinnamon 6.6 (X11), en KDE Plasma 6 (X11), en Xfce 4.20 (X11) sobre Debian 13 (kernel
6.12, GTK 4.18.6), en una pantalla X11 virtual (Xvfb), en Wayland con sway 1.9 (layer-shell y wlr-foreign-toplevel) y
en Weston, donde avisa que no puede poner un dock. Otros escritorios, como GNOME, KDE Plasma en Wayland y labwc, y
lectores de pantalla como Orca, todavía no se probaron.

## Comprobaciones

| Comando | Qué demuestra |
|---|---|
| `make check` | `muelle --selftest=build/selftest.log`, y después `tools/audit_sources.py`. |
| `muelle --selftest=<registro>` | Unos segundos, con datos descartables: cada texto de la interfaz en los tres idiomas con los mismos marcadores, el archivo de configuración (se lee tal como se escribió, se conservan los campos de versiones nuevas, un icono o un ajuste ilegible se descarta solo y se guarda aparte, los valores fuera de rango se corrigen, la copia previa a cada guardado, a la que se recurre si el archivo no se puede leer en absoluto), los iconos de cada pantalla, qué ventana pertenece a qué icono, los archivos soltados en el dock, la ampliación, el inicio con la sesión, las versiones, la firma del autor (solo para este programa, esa versión y esos bytes) y el instalador de actualizaciones (no deja que lo ejecute nadie más que root; instala su propia copia comprobada, desde una carpeta nueva en `/var/cache` que se borra después, y rechaza con el código de salida 3 un paquete cambiado, un enlace u otra versión; se comprueba con `build/test/install-update`, una copia que `make check` compila solo para esto y que nunca se instala, que corre sin root, con una carpeta de la prueba en lugar de `/` y sustitutos de `apt-get` y `dpkg-deb`). Con pantalla (X11), también una ventana del dock durante medio segundo: cerrarla desde afuera sale de Muelle. Código de salida = fallas. |
| `make check-network` | Lo mismo, más la última versión en GitHub, cuyo paquete debe llevar una firma válida (`.sigv2`). |
| `tools/check_wayland.sh` | El dock en un sway privado sin pantalla: una superficie layer-shell que reserva su franja, junto a una aplicación que sway lista. Toma una captura, para revisar a ojo que el dock muestra esa aplicación con su punto. |
| `tools/audit_sources.py` | Cabeceras de licencia, comentarios en inglés, fines de línea, la versión solo en `src/version.h`, cada texto de la interfaz en los tres idiomas, y nada de código muerto (cada función usada, cada declaración definida; la comprobación se calibra primero). |

---

## Licencia

Software libre bajo la **GNU General Public License, versión 2 únicamente** (GPL-2.0-only), sin garantía — ver
[`LICENSE`](LICENSE). © 2026 Gabriel Castiglia.

El icono es el barco de tres palos armado del grabado de Frans Huys según Pieter Bruegel el Viejo (Los veleros, hacia
1561-1565), Museo Metropolitano de Arte, dominio público (CC0).

| Proyecto | Papel en Muelle | Licencia |
|---|---|---|
| [gtk4-layer-shell](https://github.com/wmww/gtk4-layer-shell), de Sophie Winter | El dock en Wayland, compilado desde `vendor/gtk4-layer-shell` | [MIT](vendor/gtk4-layer-shell/LICENSE) |
| [wlr-protocols](https://gitlab.freedesktop.org/wlroots/wlr-protocols) | Las ventanas abiertas en Wayland (`vendor/wlr-protocols`) | HPND (en el archivo) |
| [GTK 4](https://gtk.org), [libsoup](https://libsoup.org), [JSON-GLib](https://gitlab.gnome.org/GNOME/json-glib), [GnuTLS](https://gnutls.org), [Wayland](https://wayland.freedesktop.org), Xlib | Interfaz, red, configuración, firmas, la pantalla | LGPL / MIT |
