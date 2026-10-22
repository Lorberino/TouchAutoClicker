# Touch Auto Clicker — un solo botón ON/OFF (Android + PC)

Autoclicker para Geometry Dash **2.2081** (Geode) con **un único botón flotante**:

- **Tocar** el botón `AC OFF / AC ON` = activar o apagar.
- **Arrastrarlo** = moverlo (se recuerda la posición).
- Siempre arranca **apagado** al entrar a un nivel.
- Funciona con el dedo (Android) y con el mouse (PC).

Con el autoclicker en ON, el mod pulsa y suelta el salto solo. Tus toques manuales se
ignoran mientras está en ON (apágalo con el botón para volver a jugar normal).

## Ajustes (en la página de ajustes del mod dentro de Geode)

| Ajuste | Qué hace |
|--------|----------|
| Clicks per second | 1 – 60 clics por segundo (por defecto 10) |
| Hold time (%) | Cuánto dura cada clic pulsado respecto al tiempo entre clics (por defecto 50 %) |
| Only click while holding | OFF: clica solo. ON: solo clica mientras mantienes la pantalla pulsada |
| Button opacity (%) | Transparencia del botón flotante |

Los clics salen sincronizados con los ticks de física del juego (como un bot de clics),
así que el ritmo es estable aunque cambie la tasa de fotogramas.

## Compilar (gratis, con GitHub)

1. Crea un repositorio en GitHub y sube **todos** los archivos de esta carpeta, incluida
   `.github/workflows/build.yml` (en el celular: *Add file → Create new file*, escribe
   `.github/workflows/build.yml` y pega el contenido).
2. Pestaña **Actions** → *Build Geode Mod* → **Run workflow** (~10-15 min).
3. Al terminar en verde: abre la ejecución → **Artifacts** → `TouchAutoClicker` → descarga,
   **descomprime** y dentro está el `.geode` (trae Windows + Android 32/64 bits).
4. Android: copia el `.geode` a la carpeta `geode/mods` del Geode Launcher
   (normalmente `Android/media/com.geode.launcher/game/geode/mods/`).
   PC: ponlo en la carpeta `geode/mods` de tu Geometry Dash.

## Importante

- No pude compilarlo con el SDK real de Geode ni probarlo en un teléfono (mi entorno no tiene
  red ni NDK). Verifiqué la sintaxis y la lógica de los clics con un entorno simulado
  (ritmo de CPS, modo mantener, apagar con el clic pulsado, jugador muerto). Si Actions sale
  en rojo, pásame el log del job que falló y lo corrijo.
- Los clics van al jugador 1 (en modo dual se mueven los dos a la vez, como un toque normal).
