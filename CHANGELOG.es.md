# Historial de cambios

[English](CHANGELOG.md) · **Español** · [日本語](CHANGELOG.ja.md)

## 2.6.4 — 2026-12-10

- En los escritorios cuyo gestor de ventanas dibuja sombras bajo los docks (Xfce), ya no aparece una línea oscura
  suelta a lo largo de la pantalla, un poco separada del panel fijo o del dock flotante: la sombra seguía el borde de
  la ventana del dock, que es más ancha que la barra para dejar lugar a los iconos que crecen o rebotan. La ventana
  del dock ya no recibe esa sombra.
- Probado en Xfce 4.20 (X11) sobre Debian 13.

## 2.6.3 — 2026-12-09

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
