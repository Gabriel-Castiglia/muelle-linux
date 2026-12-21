# Historial de cambios

[English](CHANGELOG.md) · **Español** · [日本語](CHANGELOG.ja.md)

## 2.6.9 — 2026-12-21

Corregido:

- Cuando una pantalla cambia de resolución o de escala, el dock se vuelve a armar con el tamaño nuevo; antes se quedaba
  con el viejo y podía no llegar al final de la pantalla.

## 2.6.8 — 2026-12-16

Cambiado:

- Una aplicación abierta que se suelta justo después del último icono fijado queda fijada, como en Muelle para Windows.
- La búsqueda diaria de actualizaciones cuenta solo cuando llegó a GitHub: sin red se vuelve a intentar una hora después.
- La pantalla elegida para el dock se reconoce por su fabricante, modelo y conector, y por su tamaño: otra pantalla
  enchufada en el mismo conector no se toma por ella.
- Cuando otra versión de Muelle lee la configuración por primera vez, se guarda tal como estaba en
  `config.before-<versión>.json`.
- Las actualizaciones ofrecen siempre el paquete amd64, el único que se publica.
- Las imágenes del dock del README y de las guías se toman sobre un fondo liso.

## 2.6.7 — 2026-12-16

Cambiado:

- La firma de una actualización ahora cubre el programa y la versión además del paquete (`.deb.sigv2`, que ocupa el
  lugar de `.deb.sig`): se rechaza un paquete de otro programa o de otra versión, aunque lo haya firmado el autor. Una
  versión sin esa firma solo se ofrece como página. Las versiones publicadas llevan las dos, así que Muelle 2.6.6 y los
  anteriores se siguen actualizando solos.

## 2.6.6 — 2026-12-16

Corregido:

- Un doble clic o Intro sobre una aplicación de la lista «Agregar aplicación…» cerraba Muelle.
- Quitar un icono mientras todavía rebotaba podía cerrar Muelle.
- «Finalizar tarea» ya no termina un proceso de esta computadora por una ventana que viene de otra (`ssh -X`), ni usa
  una ventana que se cerró con el menú abierto.
- Desconectar una pantalla ya no deja al dock usándola por un momento, y la ventana de configuración abierta vuelve a
  listar las pantallas.
- Un arrastre interrumpido devuelve los iconos a su lugar; podía mover el icono o sacarlo del dock.
- Con «Acerca de Muelle» abierto desde Configuración, el dock responde como siempre.
- Un icono rebota 6 segundos como máximo, hagan lo que hagan las demás ventanas.
- El dock conserva su franja de pantalla mientras hay una aplicación a pantalla completa al frente, así que las ventanas
  maximizadas ya no se mueven, y sigue en todos los espacios de trabajo.
- Mover o redimensionar una ventana, o un título que cambia, ya no hace que el dock arme de nuevo todos sus iconos.
- Un `config.json` que está pero no se puede abrir ya no se reemplaza por los ajustes del primer inicio. Un ajuste que no
  se puede leer va a `config.dropped-<fecha>.json`, como un icono, y el archivo que todavía tiene lo que no se pudo leer
  queda como `config.previous.json` hasta cerrar Muelle.
- Mover un control deslizante en Configuración escribe el archivo una sola vez, así que `config.previous.json` es el de
  antes del cambio.
- Mover un icono a una pila que se estaba editando lo perdía al guardar el editor; ahora el editor también lo recibe. Con
  «Bloquear dock» activo, un editor que ya estaba abierto no guarda. La misma aplicación no se agrega dos veces al dock ni
  a una pila, y una pila nueva va donde se abrió el menú.
- «Actualizar ahora» se ofrece solo al Muelle que instaló el paquete Debian, el único al que reemplaza; la versión nueva
  arranca con los argumentos que tenía Muelle. La pregunta diaria espera mientras hay una aplicación a pantalla completa
  al frente.
- El dock aparece enseguida al iniciar la sesión, aunque el portal de ajustes del escritorio tarde en responder.
- «Iniciar Muelle al iniciar sesión» usa la ruta completa del programa, muestra como desactivada una entrada que el
  escritorio desactivó, y vuelve a como estaba si no se puede cambiar.
- Los títulos de ventanas antiguas con acentos se ven bien, las animaciones duran lo mismo con cualquier frecuencia de
  refresco, y una pila más alta que la pantalla se desplaza.
- `make CFLAGS=…` compila, `muelle --shot` termina con 1 cuando no hay imagen, y `make check` pasa aunque haya al lado
  archivos que no son parte del programa.

Cambiado:

- Accesibilidad: el texto sobre el color de acento es negro o blanco, el que tenga más contraste; una pila con un solo
  acceso se lee «1 acceso».
- El editor de pilas muestra la imagen de la pila como el dock, con su fondo.

## 2.6.5 — 2026-12-13

- Las actualizaciones instalan exactamente el paquete cuya firma se comprobó. El paquete espera en la carpeta del
  usuario mientras se pide la contraseña de administrador, y otro programa del usuario podía reemplazarlo ahí antes de
  que `apt-get` lo leyera. Ahora `pkexec` ejecuta el instalador propio de Muelle (`/usr/libexec/muelle/install-update`),
  que copia el paquete a una carpeta nueva en `/var/cache` en la que solo el administrador puede escribir, comprueba
  la firma sobre esa copia (y que sea el paquete de Muelle de la versión ofrecida, no uno más viejo) e instala esa
  copia con el `apt-get` del sistema; cualquier otra cosa se rechaza. La carpeta se borra al terminar, salga bien o
  mal la actualización. El instalador solo corre como administrador, y nada de su entorno cambia dónde va la copia ni
  qué claves acepta.
- Un `config.json` que no se puede leer en absoluto ya no devuelve los ajustes del primer inicio: se guarda aparte
  como antes y se lee en su lugar `config.previous.json` (la configuración anterior al último guardado). Al guardar,
  solo un archivo que se lee como configuración pasa a ser `config.previous.json`.
- Cerrar el dock desde afuera (Alt+F4, o Cerrar en una lista de ventanas) sale de Muelle sin problemas, como Salir de
  Muelle; hasta ahora Muelle se caía.

## 2.6.4 — 2026-12-10

- En los escritorios cuyo gestor de ventanas dibuja sombras bajo los docks (Xfce), ya no aparece una línea oscura
  suelta a lo largo de la pantalla, un poco separada del panel fijo o del dock flotante: la sombra seguía el borde de
  la ventana del dock, que es más ancha que la barra para dejar lugar a los iconos que crecen o rebotan. La ventana
  del dock ya no recibe esa sombra.
- Probado en Xfce 4.20 (X11) sobre Debian 13.

## 2.6.3 — 2026-12-10

- Muelle ya no se cierra solo cuando se instalan o desinstalan apps (o cambia el tema de iconos) mientras hay un
  menú del dock abierto o se está arrastrando un icono: el dock esperaba al menú o al arrastre solo cuando se
  abrían o cerraban ventanas, no en ese caso, y un icono que ya había quitado podía volver y dibujarse.

## 2.6.2 — 2026-12-09

Arreglos encontrados al usar Muelle en KDE Plasma 6 (X11).

- El panel fijo queda dentro del espacio que dejan libre los otros paneles: a la izquierda o a la derecha empieza
  debajo de un panel de arriba y termina encima de uno de abajo (y lo mismo a lo ancho, en un panel arriba o
  abajo). Sigue a esos paneles cuando aparecen, se van o cambian de tamaño.
- La ventana de un panel del escritorio ya no aparece en el dock como una app abierta: los tipos de una ventana se
  leen en orden y decide el primero que Muelle conoce, como dice el estándar EWMH (un panel de KDE dice que es un
  dock y, para los gestores de ventanas que no conocen los docks, también una ventana común).

## 2.6.1 — 2026-11-30

Documentación, página man y guías.

- La página man y `muelle --help` dan las mismas formas, opciones y textos, con el código de salida y todos los
  archivos.
- Las guías de usuario llevan cada lista, encabezado e imagen del README: los pasos numerados siguen numerados, las
  líneas bajo un punto de una lista quedan en él, y los enlaces que apuntaban fuera de la guía llevan al README en
  GitHub.
- Lo que todavía no se probó (otros escritorios, lectores de pantalla, XWayland) lo dice; los requisitos dicen para
  qué está hecho Muelle y dónde se probó.
- Capturas nuevas, entre ellas el dock oscuro; en Configuración, la etiqueta de una opción que no vale para el estilo
  elegido se atenúa con ella.

## 2.6.0 — 2026-11-30

La primera versión para Linux, con las funciones de Muelle 2.6.0 para Windows que valen en Linux.

- **GTK 4**, escrito en C. Un dock flotante con ampliación bajo el puntero, o un panel fijo de borde a borde, en
  cualquier borde de la pantalla; en la pantalla principal, en todas o en una elegida, con los mismos iconos o cada
  pantalla con los suyos. Ocultar automáticamente, reservar la franja de pantalla, apartarse ante apps a pantalla
  completa.
- **X11 y Wayland:** en X11 una ventana de tipo DOCK con su franja reservada, como hace Plank, y las ventanas abiertas
  según el gestor de ventanas (EWMH); en Wayland una superficie layer-shell (gtk4-layer-shell, incluido) y las ventanas
  abiertas según wlr-foreign-toplevel. En un escritorio Wayland sin layer-shell, funciona a través de XWayland.
- **Iconos:** aplicaciones de los menús por su id `.desktop` (siguen las actualizaciones de la app y del tema de
  iconos), cualquier archivo `.desktop`, programa o archivo; la ventana de cada app reconocida por su clase, su
  programa o su `app_id`; las apps abiertas que no están fijadas, al final; rebote al arrancar, un punto en las apps
  abiertas.
- **Pilas**, el editor de pilas (uno a la vez, sin perder nunca cambios sin guardar), Renombrar…, Bloquear dock (que
  atenúa también los botones de Configuración), Finalizar tarea, Abrir ubicación del archivo (en el gestor de
  archivos).
- **Configuración en `~/.config/muelle/config.json`:** la copia previa a cada guardado, y lo que no se puede leer se
  descarta solo y se guarda aparte; inicio con la sesión a través de `~/.config/autostart`.
- **Apariencia:** claro, oscuro o como el escritorio (el portal de configuración), doce colores, el barco del icono
  sobre un mosaico del color elegido; inglés, español y japonés.
- **Actualizaciones:** el paquete con la firma ECDSA del autor, comprobada después de la descarga y otra vez justo
  antes de `pkexec apt-get install`; la versión nueva se abre sola y lo dice.
- **No portado**, porque Linux no tiene algo así: abrir una app con permisos de administrador desde su menú, las
  apps de Microsoft Store y los objetos del shell, el instalador de Windows y su MSI.
- Un paquete Debian sin avisos de lintian, una página man, guías de usuario en Word y PDF en los tres idiomas, una
  autoprueba y una auditoría del código.
