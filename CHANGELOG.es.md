# Historial de cambios

[English](CHANGELOG.md) · **Español** · [日本語](CHANGELOG.ja.md)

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
- **Actualizaciones:** el paquete con la firma ECDSA del autor, comprobada antes y justo antes de
  `pkexec apt-get install`; la versión nueva se abre sola y lo dice.
- **No portado**, porque Linux no tiene algo así: abrir una app con permisos de administrador desde su menú, las apps de Microsoft Store y los
  objetos del shell, el instalador de Windows y su MSI.
- Un paquete Debian sin avisos de lintian, una página man, guías de usuario en Word y PDF en los tres idiomas, una
  autoprueba y una auditoría del código.
