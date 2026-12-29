// The unified string table of the CraftedRecomp interface (F1 panel, game-side pages and launcher), in English (en)
// and Spanish (es). Every entry has a stable key, its English text and its Spanish text (UTF-8 with accents). A
// translation that is missing or empty falls back to English; an unknown key falls back to the English text the caller
// passed, or to the key itself.
//
// The table is header-only on purpose: the runtime build, the launcher build and the host-only tests pick it up without
// any extra translation unit. Lookups are linear over a few hundred entries, which is nothing for a painted panel.
//
// Active interface language (locale_lang): CRAFTED_UI_LANG (auto, en, es) wins when set to en or es. Otherwise
// CRAFTED_LANG decides: es and es-419 show Spanish, any other explicit game language shows English, and auto (the
// default) follows the operating system's UI language (Spanish when it starts with es, English otherwise). The value
// is read on each call, so changing it in the F1 panel switches the interface as soon as Apply saves it.
#pragma once
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "cfg.h"

// platform/platform.h declares many host symbols with the runtime's types; the launcher has its own declarations for
// some of them, so only the one function the language resolver needs is declared here.
const char *plat_ui_language(void);

enum { LOCALE_EN = 0, LOCALE_ES = 1 };

typedef struct {
    const char *key;
    const char *en;
    const char *es;
} LocaleEntry;

static const LocaleEntry locale_table[] = {
    // ---- F1 panel: quit panel, headers, bars and prompts
    {"ui.quit.resume", "Resume", "Continuar"},
    {"ui.pc_settings", "PC Settings", "Ajustes del PC"},
    {"ui.quit.quit", "Quit game", "Salir del juego"},
    {"ui.restart_to_apply", "Restart to apply", "Reinicia para aplicar"},
    {"ui.restart_marker", "restart", "reiniciar"},
    {"ui.options.also", "Also in Options > PC Settings", "También en Opciones > Ajustes del PC"},
    {"ui.options.open", "PC Settings is open in Options", "Ajustes del PC está abierto en Opciones"},

    // ---- F1 panel: Map controls page
    {"ui.map.keyboard", "Keyboard", "Teclado"},
    {"ui.map.gamepad", "Gamepad", "Mando"},
    {"ui.map.press_key", "Press a key", "Pulsa una tecla"},
    {"ui.map.press_button", "Press a button", "Pulsa un botón"},
    {"ui.map.lstick", "L Stick", "Palanca izq."},
    {"ui.map.rstick", "R Stick", "Palanca der."},
    {"ui.map.press_key_for", "Press the key for %s. Escape cancels.",
     "Pulsa la tecla para %s. Escape cancela."},
    {"ui.map.press_button_for", "Press the gamepad button or trigger for %s. Escape cancels.",
     "Pulsa el botón o gatillo del mando para %s. Escape cancela."},
    {"ui.map.locked", "That input is locked to another action by an environment variable. Choose a different input.",
     "Una variable de entorno tiene esa entrada asignada a otra acción. Elige otra entrada."},
    {"ui.map.hint", "Left / Right pick a column. %s, then press the new key or button. %s or Delete clears.%s",
     "Izquierda / Derecha eligen una columna. %s y luego pulsa la nueva tecla o botón. %s o Supr borra.%s"},
    {"ui.map.hint_pad_always", " The gamepad's stick always works.", " La palanca del mando siempre funciona."},
    {"ui.help.env_override", "%s is set in the environment, which wins over this page.",
     "%s está definido en el entorno y tiene prioridad sobre esta página."},
    {"ui.help.saved_restart",
     "Saved. The game uses this value from its next start: quit the game and start it again.",
     "Guardado. El juego usa este valor desde su próximo inicio: cierra el juego y vuelve a abrirlo."},
    {"ui.help.apply_row",
     "Saves the changed values (in yellow) of every tab to settings.ini in the profile folder and puts them in effect. "
     "Rows marked for the next start need a restart.",
     "Guarda los valores cambiados (en amarillo) de todas las pestañas en settings.ini dentro de la carpeta del perfil "
     "y los aplica. Las filas marcadas para el próximo inicio necesitan reiniciar."},

    // ---- F1 panel: button bar and prompts
    {"ui.bar.keep", "Keep", "Conservar"},
    {"ui.bar.revert", "Revert", "Deshacer"},
    {"ui.bar.confirm", "Confirm", "Confirmar"},
    {"ui.bar.back", "Back", "Volver"},
    {"ui.bar.keep_editing", "Keep editing", "Seguir editando"},
    {"ui.bar.ok", "OK", "Aceptar"},
    {"ui.bar.tab", "Tab", "Pestaña"},
    {"ui.prompt.keep_display", "Keep display settings?", "¿Conservar los ajustes de pantalla?"},
    {"ui.prompt.reverting", "Reverting in %u seconds", "Se restaura en %u segundos"},
    {"ui.prompt.apply_changes", "Apply your changes?", "¿Aplicar los cambios?"},
    {"ui.prompt.not_applied_one", "%d change not applied", "%d cambio sin aplicar"},
    {"ui.prompt.not_applied_many", "%d changes not applied", "%d cambios sin aplicar"},
    {"ui.apply", "Apply", "Aplicar"},
    {"ui.apply_one", "Apply (%d change)", "Aplicar (%d cambio)"},
    {"ui.apply_many", "Apply (%d changes)", "Aplicar (%d cambios)"},
    {"ui.prompt.discard", "Discard", "Descartar"},
    {"ui.prompt.could_not_apply", "Could not apply", "No se pudo aplicar"},
    {"ui.prompt.mode_failed",
     "The window could not switch modes. Try another mode or size. Your changes are still waiting.",
     "La ventana no pudo cambiar de modo. Prueba otro modo u otro tamaño. Tus cambios siguen pendientes."},
    {"ui.prompt.save_failed",
     "Could not save settings.ini. Check the profile folder and its permissions, then apply again. Your changes are "
     "still waiting.",
     "No se pudo guardar settings.ini. Revisa la carpeta del perfil y sus permisos y vuelve a aplicar. Tus cambios "
     "siguen pendientes."},

    // ---- tabs and rows (matched by their English text from settings_schema.c)
    {"tab.display", "Display", "Pantalla"},
    {"tab.graphics", "Graphics", "Gráficos"},
    {"tab.audio", "Audio", "Audio"},
    {"tab.controls", "Controls", "Controles"},
    {"tab.general", "General", "General"},
    {"tab.map_controls", "Map controls", "Asignar botones"},
    {"row.window_mode", "Window mode", "Modo de ventana"},
    {"row.window_size", "Window size", "Resolución"},
    {"row.aspect", "Picture fit", "Ajuste de imagen"},
    {"row.game_aspect", "Game aspect", "Formato del juego"},
    {"row.frame_limit", "Frame limit", "Límite de FPS"},
    {"row.vsync", "VSync", "VSync"},
    {"row.camera_width", "Camera width", "Ancho de cámara"},
    {"row.restore_defaults", "Restore defaults", "Restablecer valores"},
    {"row.graphics_preset", "Graphics preset", "Preajuste gráfico"},
    {"row.upscaler", "Upscaler", "Reescalado"},
    {"row.fsr_sharpness", "FSR sharpness", "Nitidez FSR"},
    {"row.scene_scale", "3D render scale", "Escala 3D"},
    {"row.dynamic_res", "Dynamic resolution", "Resolución dinámica"},
    {"row.aniso", "Anisotropic filtering", "Filtro anisotrópico"},
    {"row.brightness", "Brightness", "Brillo"},
    {"row.saturation", "Saturation", "Saturación"},
    {"row.sharpen", "Sharpening", "Nitidez"},
    {"row.vignette", "Vignette", "Viñeta"},
    {"row.dof", "Depth of field", "Profundidad de campo"},
    {"row.aa", "Anti-aliasing", "Antialiasing"},
    {"row.shadows", "Shadows", "Sombras"},
    {"row.bloom", "Bloom", "Resplandor"},
    {"row.master_volume", "Master volume", "Volumen general"},
    {"row.game_mix", "Game mix", "Audio del juego"},
    {"row.music", "Music", "Música"},
    {"row.voices", "Voices", "Voces"},
    {"row.effects", "Effects", "Efectos"},
    {"row.movie_mix", "Movie mix", "Audio de videos"},
    {"row.mute_background", "Mute in background", "Silenciar en segundo plano"},
    {"row.output_device", "Output device", "Salida de audio"},
    {"row.controller", "Controller", "Mando activo"},
    {"row.p2_input", "Player 2 input", "Entrada del jugador 2"},
    {"row.rumble", "Rumble", "Vibración"},
    {"row.hd_rumble", "HD rumble", "Vibración HD"},
    {"row.left_deadzone", "Left stick dead zone", "Zona muerta izquierda"},
    {"row.right_deadzone", "Right stick dead zone", "Zona muerta derecha"},
    {"row.invert_right_x", "Invert right stick X", "Invertir eje X derecho"},
    {"row.invert_right_y", "Invert right stick Y", "Invertir eje Y derecho"},
    {"row.stick_speed", "Right stick speed", "Velocidad palanca der."},
    {"row.mouse_camera", "Mouse camera", "Cámara con ratón"},
    {"row.mouse_sensitivity", "Mouse sensitivity", "Sensibilidad del ratón"},
    {"row.glyphs", "Button glyphs", "Iconos de botones"},
    {"row.map_reset", "Reset all bindings", "Restablecer botones"},
    {"row.console_mode", "Console mode", "Modo de consola"},
    {"row.text_language", "Text language", "Idioma del texto"},
    {"row.ui_language", "Interface language", "Idioma de la interfaz"},
    {"row.run_background", "Run in background", "Jugar en segundo plano"},
    {"row.pad_background", "Gamepad in background", "Mando en segundo plano"},
    {"row.fps_overlay", "FPS overlay", "Mostrar FPS"},
    {"row.report_problem", "Report a problem", "Informar de un problema"},

    // ---- choice labels and values
    {"choice.open", "Open", "Abrir"},
    {"choice.auto", "Auto", "Automático"},
    {"choice.on", "On", "Sí"},
    {"choice.off", "Off", "No"},
    {"choice.unlimited", "Unlimited", "Sin límite"},
    {"choice.docked", "Docked", "Base"},
    {"choice.handheld", "Handheld", "Portátil"},
    {"choice.windowed", "Windowed", "Ventana"},
    {"choice.borderless", "Borderless", "Sin bordes"},
    {"choice.fullscreen", "Fullscreen", "Pantalla completa"},
    {"choice.fast", "Fast", "Rápida"},
    {"choice.fit", "Fit", "Ajustar"},
    {"choice.stretch", "Stretch", "Estirar"},
    {"choice.native", "Native", "Nativa"},
    {"choice.full", "Full", "Completa"},
    {"choice.muted", "Muted", "Silencio"},
    {"choice.normal", "Normal", "Normal"},
    {"choice.low", "Low", "Baja"},
    {"choice.balanced", "Balanced", "Equilibrado"},
    {"choice.high", "High", "Alto"},
    {"choice.ultra", "Ultra", "Ultra"},
    {"choice.custom", "Custom", "Personalizado"},
    {"choice.game", "Game", "Juego"},
    {"choice.gamepad", "Gamepad", "Mando"},
    {"choice.keyboard", "Keyboard", "Teclado"},
    {"choice.generic", "Generic", "Genérico"},
    {"choice.xbox", "Xbox", "Xbox"},
    {"choice.dualsense", "DualSense", "DualSense"},
    {"choice.switch", "Switch", "Switch"},
    {"choice.steamdeck", "Steam Deck", "Steam Deck"},
    {"choice.legiongo", "Legion Go", "Legion Go"},
    {"choice.strong", "Strong", "Fuerte"},
    {"choice.bilinear", "Bilinear (game)", "Bilineal (juego)"},
    {"choice.sharp_off", "0 (off)", "0 (desactivado)"},
    {"choice.english", "English", "Inglés"},
    {"choice.spanish", "Spanish", "Español"},
    {"choice.lang_en_us", "English (US)", "Inglés (EE. UU.)"},
    {"choice.lang_en_gb", "English (UK)", "Inglés (Reino Unido)"},
    {"choice.lang_ja", "Japanese", "Japonés"},
    {"choice.lang_fr", "French", "Francés"},
    {"choice.lang_fr_ca", "French (Canada)", "Francés (Canadá)"},
    {"choice.lang_de", "German", "Alemán"},
    {"choice.lang_es_419", "Spanish (Latin America)", "Español (Latinoamérica)"},
    {"choice.lang_it", "Italian", "Italiano"},
    {"choice.lang_nl", "Dutch", "Neerlandés"},
    {"choice.lang_ru", "Russian", "Ruso"},
    {"choice.lang_ko", "Korean", "Coreano"},
    {"choice.lang_zh_hans", "Chinese (simplified)", "Chino (simplificado)"},
    {"choice.lang_zh_hant", "Chinese (traditional)", "Chino (tradicional)"},

    // ---- action labels (matched by their title-cased English text from input.c)
    {"action.lstick_click", "L Stick Click", "Clic palanca izq."},
    {"action.rstick_click", "R Stick Click", "Clic palanca der."},
    {"action.dpad_up", "D-Pad Up", "Cruceta arriba"},
    {"action.dpad_down", "D-Pad Down", "Cruceta abajo"},
    {"action.dpad_left", "D-Pad Left", "Cruceta izquierda"},
    {"action.dpad_right", "D-Pad Right", "Cruceta derecha"},
    {"action.lstick_up", "L Stick Up", "Palanca izq. arriba"},
    {"action.lstick_down", "L Stick Down", "Palanca izq. abajo"},
    {"action.lstick_left", "L Stick Left", "Palanca izq. izquierda"},
    {"action.lstick_right", "L Stick Right", "Palanca izq. derecha"},
    {"action.rstick_up", "R Stick Up", "Palanca der. arriba"},
    {"action.rstick_down", "R Stick Down", "Palanca der. abajo"},
    {"action.rstick_left", "R Stick Left", "Palanca der. izquierda"},
    {"action.rstick_right", "R Stick Right", "Palanca der. derecha"},

    // ---- help texts (keyed by help.<CRAFTED_ key without prefix>)
    {"help.WINDOW_MODE",
     "Borderless: a window over the whole monitor. Fullscreen: the monitor is the game's alone, at the window size. "
     "F11 switches too. You confirm the new mode within 15 seconds. Takes effect on Apply.",
     "Sin bordes: una ventana sobre todo el monitor. Pantalla completa: el monitor es solo del juego, al tamaño de la "
     "ventana. F11 también cambia de modo. Confirmas el modo nuevo en 15 segundos. Se aplica con Aplicar."},
    {"help.WINDOW_SIZE",
     "Windowed uses this size. Fullscreen picks the nearest supported mode. Borderless uses the desktop. You confirm the "
     "new size within 15 seconds. Takes effect on Apply.",
     "Ventana usa este tamaño. Pantalla completa elige el modo compatible más cercano. Sin bordes usa el escritorio. "
     "Confirmas el tamaño nuevo en 15 segundos. Se aplica con Aplicar."},
    {"help.ASPECT",
     "Fit: the picture keeps its shape, with black bars in a window of another shape. Stretch: it fills the window. "
     "Takes effect on Apply.",
     "Ajustar: la imagen conserva su forma, con barras negras en una ventana de otra forma. Estirar: llena la ventana. "
     "Se aplica con Aplicar."},
    {"help.GAME_ASPECT",
     "The shape of the 3D view and the interface. Auto follows the window's shape. Wider shapes show more at the sides; "
     "16:10 keeps the height and trims the sides. Applies the next time you start the game.",
     "La forma de la vista 3D y de la interfaz. Automático sigue la forma de la ventana. Los formatos más anchos "
     "muestran más a los lados; 16:10 conserva la altura y recorta los lados. Se aplica la próxima vez que inicies el "
     "juego."},
    {"help.FPS_LIMIT",
     "Display follows the monitor's refresh rate up to 240 FPS. Unlimited removes the cap. Other caps can be typed into "
     "settings.ini or the launcher. Above 60 FPS is experimental and can cause glitches. Takes effect on Apply.",
     "Pantalla sigue la frecuencia del monitor hasta 240 FPS. Sin límite quita el tope. Otros límites se pueden "
     "escribir en settings.ini o en el lanzador. Por encima de 60 FPS es experimental y puede causar fallos. Se aplica "
     "con Aplicar."},
    {"help.VK_PRESENT",
     "Fast: no tearing or waiting, extra frames dropped. On: waits for the monitor. Off: no waiting, may tear. Takes "
     "effect on Apply.",
     "Rápida: sin desgarros ni espera, descarta cuadros sobrantes. Sí: espera al monitor. No: no espera y puede "
     "desgarrar la imagen. Se aplica con Aplicar."},
    {"help.CAMERA_WIDTH",
     "Widens or narrows the camera's horizontal view. 100% matches the 16:9 view; higher values show more at the sides "
     "and lower values less. Takes effect on Apply.",
     "Amplía o reduce el campo horizontal de la cámara. 100% coincide con la vista 16:9; los valores más altos muestran "
     "más a los lados y los más bajos, menos. Se aplica con Aplicar."},
    {"help.PRESET",
     "Sets the 3D render scale, upscaler, anti-aliasing, depth of field, shadows, bloom and dynamic resolution together. "
     "It shows Custom after you change one of those settings yourself. Takes effect on Apply.",
     "Ajusta a la vez la escala 3D, el reescalado, el antialiasing, la profundidad de campo, las sombras, el resplandor "
     "y la resolución dinámica. Pasa a Personalizado si cambias uno de esos ajustes. Se aplica con Aplicar."},
    {"help.UPSCALER",
     "FSR 1 sharpens. Bilinear is softer. FSR 3.1 and DLSS are experimental and may leave trails. DLSS needs an RTX GPU "
     "and NVIDIA's DLSS library. If either fails, FSR 1 takes over. Takes effect on Apply.",
     "FSR 1 aporta nitidez. Bilineal es más suave. FSR 3.1 y DLSS son experimentales y pueden dejar estelas. DLSS "
     "necesita una GPU RTX y la biblioteca DLSS de NVIDIA. Si alguno falla, FSR 1 toma el relevo. Se aplica con "
     "Aplicar."},
    {"help.FSR_SHARPNESS",
     "How much FSR sharpens the upscaled 3D scene. 0 turns its sharpening pass off. Takes effect on Apply.",
     "Cuánto enfoca FSR la escena 3D reescalada. 0 desactiva su pase de enfoque. Se aplica con Aplicar."},
    {"help.SCENE_SCALE",
     "Experimental. Scales each side of the 3D scene against the game's own resolution, from 50% to 200%. Dynamic "
     "resolution uses this as its ceiling. The HUD keeps its resolution. Takes effect on Apply.",
     "Experimental. Escala cada lado de la escena 3D respecto a la resolución del propio juego, de 50% a 200%. La "
     "resolución dinámica usa este valor como límite máximo. El HUD conserva su resolución. Se aplica con Aplicar."},
    {"help.DYNAMIC_RES",
     "Off keeps the internal 3D resolution fixed during gameplay and turns the engine's dynamic resolution off. On "
     "follows the Switch behavior. Takes effect on Apply.",
     "No mantiene fija la resolución interna 3D durante el juego y desactiva la resolución dinámica del motor. Sí "
     "sigue el comportamiento de Switch. Se aplica con Aplicar."},
    {"help.ANISO",
     "Keeps tiled textures sharper at an angle. Higher levels can cost GPU time. Game keeps the original filtering. "
     "Off disables the added filtering. Takes effect on Apply.",
     "Mantiene las texturas repetidas más nítidas en ángulo. Los niveles altos pueden costar tiempo de GPU. Juego "
     "conserva el filtrado original. No: desactiva el filtrado añadido. Se aplica con Aplicar."},
    {"help.BRIGHTNESS",
     "Adjusts the final picture. 100% keeps the original brightness. Takes effect on Apply.",
     "Ajusta la imagen final. 100% conserva el brillo original. Se aplica con Aplicar."},
    {"help.SATURATION",
     "Adjusts the colours' intensity. 0% is grey, 100% keeps the original colours. Takes effect on Apply.",
     "Ajusta la intensidad de los colores. 0% es gris, 100% conserva los colores originales. Se aplica con Aplicar."},
    {"help.SHARPEN",
     "Sharpens the final picture. Off keeps the image unchanged. Higher values add a stronger edge boost. Takes "
     "effect on Apply.",
     "Aumenta la nitidez de la imagen final. No: mantiene la imagen tal cual. Los valores altos añaden un realce de "
     "bordes más fuerte. Se aplica con Aplicar."},
    {"help.VIGNETTE",
     "Adds a soft darkening around the edges of the final picture. Off keeps the whole picture at full brightness. "
     "Takes effect on Apply.",
     "Añade un oscurecimiento suave alrededor de los bordes de la imagen final. No: mantiene toda la imagen a pleno "
     "brillo. Se aplica con Aplicar."},
    {"help.DOF",
     "Off disables depth of field for a sharper image and better performance. Native keeps the Switch blur scale. "
     "Full scales depth-of-field blur with resolution. Takes effect on Apply.",
     "No: desactiva la profundidad de campo para una imagen más nítida y mejor rendimiento. Nativa mantiene la escala "
     "de desenfoque de Switch. Completa escala el desenfoque con la resolución. Se aplica con Aplicar."},
    {"help.AA",
     "SMAA 1x smooths edges with a small cost. FXAA is cheaper and softer. Off disables anti-aliasing. Takes effect on "
     "Apply.",
     "SMAA 1x suaviza los bordes con un coste pequeño. FXAA es más económico y suave. No desactiva el antialiasing. Se "
     "aplica con Aplicar."},
    {"help.SHADOWS",
     "Turns the scene's dynamic shadows on or off. Takes effect on Apply.",
     "Activa o desactiva las sombras dinámicas de la escena. Se aplica con Aplicar."},
    {"help.BLOOM",
     "Adds a soft glow around bright lights and highlights. Takes effect on Apply.",
     "Añade un resplandor suave alrededor de luces y brillos. Se aplica con Aplicar."},
    {"help.VOLUME",
     "Adjusts all game audio. Muted is silence. Your system volume stays the same. Takes effect on Apply.",
     "Ajusta todo el audio del juego. Silencio no deja oír nada. El volumen del sistema no cambia. Se aplica con "
     "Aplicar."},
    {"help.GAME_VOLUME",
     "Overall gameplay level after Music, Voices and Effects. Master volume also applies. Takes effect on Apply.",
     "Nivel general del juego después de Música, Voces y Efectos. El volumen general también cuenta. Se aplica con "
     "Aplicar."},
    {"help.MUSIC_VOLUME",
     "Music routed through the game's music bus. Movie soundtracks follow Movie mix. Takes effect on Apply.",
     "Música que pasa por el bus de música del juego. Las bandas sonoras de los videos siguen Audio de videos. Se "
     "aplica con Aplicar."},
    {"help.VOICE_VOLUME",
     "Character dialogue. Creature calls and sounds mixed with actions follow Effects. Takes effect on Apply.",
     "Diálogos de los personajes. Los sonidos y llamadas de criaturas mezclados con acciones siguen Efectos. Se aplica "
     "con Aplicar."},
    {"help.EFFECTS_VOLUME",
     "Actions, surroundings, creature calls and interface sounds. Takes effect on Apply.",
     "Acciones, entorno, llamadas de criaturas y sonidos de la interfaz. Se aplica con Aplicar."},
    {"help.MOVIE_VOLUME",
     "The separate audio stream of movies. Sounds the game plays over a movie keep their game mix level. Takes effect "
     "on Apply.",
     "El audio separado de los videos. Los sonidos que el juego reproduce sobre un video mantienen el nivel de Audio "
     "del juego. Se aplica con Aplicar."},
    {"help.BACKGROUND_MUTE",
     "Silences the game while another window has the focus. Returning restores your volume. Takes effect on Apply.",
     "Silencia el juego mientras otra ventana tiene el foco. Al volver se restaura el volumen. Se aplica con Aplicar."},
    {"help.OUTPUT_DEVICE",
     "Auto follows your system's output. A numbered device is used if it is there, else Auto. Applies the next time you "
     "start the game.",
     "Automático sigue la salida del sistema. Un dispositivo numerado se usa si está disponible; si no, Automático. Se "
     "aplica la próxima vez que inicies el juego."},
    {"help.ACTION_MAP_CONTROLS",
     "Choose a Switch button or stick direction, then assign your own keys or gamepad buttons.",
     "Elige un botón o una dirección de palanca de Switch y asígnale tus teclas o botones del mando."},
    {"help.CONTROLLER",
     "Auto keeps the current gamepad. A numbered slot switches to that connected gamepad, or another one if it is "
     "missing. Takes effect on Apply.",
     "Automático mantiene el mando actual. Una ranura numerada cambia a ese mando conectado, u otro si no está. Se "
     "aplica con Aplicar."},
    {"help.P2_INPUT",
     "Chooses how Player 2 is controlled. Auto uses a second gamepad when one is connected, or the keyboard otherwise. "
     "Gamepad uses only a second gamepad. Keyboard uses the keyboard. Off turns Player 2 input off. Takes effect on "
     "Apply.",
     "Elige cómo se controla el jugador 2. Automático usa un segundo mando si hay uno conectado o el teclado en caso "
     "contrario. Mando usa solo un segundo mando. Teclado usa el teclado. No desactiva la entrada del jugador 2. Se "
     "aplica con Aplicar."},
    {"help.RUMBLE",
     "How strongly the gamepad rumbles when the game vibrates the controller. Off: never. Takes effect on Apply.",
     "Con cuánta fuerza vibra el mando cuando el juego lo hace vibrar. No: nunca. Se aplica con Aplicar."},
    {"help.HD_RUMBLE",
     "Uses DualSense HD rumble over USB or Bluetooth when available, falling back to standard controller vibration. "
     "Takes effect on Apply.",
     "Usa la vibración HD de DualSense por USB o Bluetooth cuando está disponible y, si no, la vibración estándar del "
     "mando. Se aplica con Aplicar."},
    {"help.LEFT_DEADZONE",
     "Raise this if your character moves when you let go of the stick. Lower values answer smaller movements. Takes "
     "effect on Apply.",
     "Sube este valor si el personaje se mueve al soltar la palanca. Los valores bajos responden a movimientos más "
     "pequeños. Se aplica con Aplicar."},
    {"help.RIGHT_DEADZONE",
     "Raise this if the camera drifts when you let go of the stick. Takes effect on Apply.",
     "Sube este valor si la cámara se mueve al soltar la palanca. Se aplica con Aplicar."},
    {"help.INVERT_RIGHT_X",
     "Reverses left and right for the right stick and its keyboard bindings, menus included. Takes effect on Apply.",
     "Invierte izquierda y derecha en la palanca derecha y sus teclas, incluidos los menús. Se aplica con Aplicar."},
    {"help.INVERT_RIGHT_Y",
     "Reverses up and down for the right stick and its keyboard bindings, menus included. Takes effect on Apply.",
     "Invierte arriba y abajo en la palanca derecha y sus teclas, incluidos los menús. Se aplica con Aplicar."},
    {"help.STICK_SENSITIVITY",
     "Scales the physical right stick after its dead zone. Higher values reach full turning speed sooner. Takes effect "
     "on Apply.",
     "Escala la palanca derecha física después de su zona muerta. Los valores altos alcanzan la velocidad máxima de "
     "giro antes. Se aplica con Aplicar."},
    {"help.MOUSE_CAMERA",
     "Hold the right mouse button and move the mouse to steer the right stick. The game limits the turning speed. "
     "Takes effect on Apply.",
     "Mantén pulsado el botón derecho del ratón y muévelo para manejar la palanca derecha. El juego limita la "
     "velocidad de giro. Se aplica con Aplicar."},
    {"help.MOUSE_SENSITIVITY",
     "How much mouse movement turns the camera while the right mouse button is held. Takes effect on Apply.",
     "Cuánto gira la cámara al mover el ratón mientras mantienes pulsado el botón derecho. Se aplica con Aplicar."},
    {"help.GLYPHS",
     "Chooses the button icons shown on screen. Auto follows the connected controller; Switch keeps the original "
     "icons. Takes effect on Apply.",
     "Elige los iconos de los botones que se ven en pantalla. Automático sigue al mando conectado; Switch mantiene los "
     "iconos originales. Se aplica con Aplicar."},
    {"help.OPERATION_MODE",
     "Whether the game runs as on a docked or a handheld console. Applies the next time you start the game.",
     "Si el juego funciona como en una consola de base o portátil. Se aplica la próxima vez que inicies el juego."},
    {"help.LANG",
     "The language of the game's text. Auto: your system's language, or English (US) when the game does not have it. "
     "Applies the next time you start the game.",
     "El idioma del texto del juego. Automático: el idioma del sistema, o Inglés (EE. UU.) si el juego no lo tiene. Se "
     "aplica la próxima vez que inicies el juego."},
    {"help.UI_LANG",
     "The language of the CraftedRecomp menus and overlay. Auto uses Spanish when the system is in Spanish and English "
     "otherwise. Takes effect on Apply.",
     "El idioma de los menús y la superposición de CraftedRecomp. Automático usa español si el sistema está en español "
     "y inglés en caso contrario. Se aplica con Aplicar."},
    {"help.ASSUME_FOCUS",
     "On keeps the game running when you switch windows. Off pauses gameplay and loading until you return. Takes effect "
     "on Apply.",
     "Sí mantiene el juego en marcha al cambiar de ventana. No pausa el juego y la carga hasta que vuelves. Se aplica "
     "con Aplicar."},
    {"help.BACKGROUND_INPUT",
     "On: the gamepad keeps controlling the game while another window has the focus, with Run in background on. The "
     "keyboard works only in the game's window. Takes effect on Apply.",
     "Sí: el mando sigue controlando el juego mientras otra ventana tiene el foco, con Jugar en segundo plano "
     "activado. El teclado solo funciona en la ventana del juego. Se aplica con Aplicar."},
    {"help.FPS_OVERLAY",
     "Shows the game's frame rate and frame time in the top left corner, averaged over half a second. Takes effect on "
     "Apply.",
     "Muestra los FPS y el tiempo de cada fotograma en la esquina superior izquierda, promediados durante medio "
     "segundo. Se aplica con Aplicar."},
    {"help.ACTION_RESTORE_DEFAULTS",
     "Stages this group's default values. Map controls has its own reset. Takes effect on Apply.",
     "Prepara los valores por defecto de este grupo. Asignar botones tiene su propio restablecimiento. Se aplica con "
     "Aplicar."},
    {"help.ACTION_MAP_RESET",
     "Stages the default keyboard and gamepad bindings. Stick settings and rumble stay as they are. Takes effect on "
     "Apply.",
     "Prepara las asignaciones por defecto de teclado y mando. Los ajustes de las palancas y la vibración no cambian. "
     "Se aplica con Aplicar."},
    {"help.ACTION_REPORT_PROBLEM",
     "Creates a diagnostic zip in profile/reports/ with system details, settings and logs. Game files, keys and saves "
     "are not included.",
     "Crea un zip de diagnóstico en profile/reports/ con datos del sistema, ajustes y registros. No incluye archivos "
     "del juego, claves ni partidas."},

    // ---- Report a problem notice banner (menu.c)
    {"ui.notice.report_ok", "Diagnostic report saved: %s", "Informe de diagnóstico guardado: %s"},
    {"ui.notice.report_fail", "Could not create the diagnostic report. Check the profile folder.",
     "No se pudo crear el informe de diagnóstico. Revisa la carpeta del perfil."},

    // ---- why a row has no effect (settings_model.c settings_row_unused)
    {"unused.env", "Controlled by the environment.", "Lo controla el entorno."},
    {"unused.borderless_size",
     "Borderless fills your monitor. Choose Windowed or Fullscreen to set a size.",
     "Sin bordes ocupa todo el monitor. Elige Ventana o Pantalla completa para fijar un tamaño."},
    {"unused.background_input",
     "Turn on Run in background to control the game while another window has focus.",
     "Activa Jugar en segundo plano para controlar el juego desde otra ventana."},
    {"unused.render_scale",
     "The CRAFTED_RENDER_SCALE test override controls the scene.",
     "La variable de prueba CRAFTED_RENDER_SCALE controla la escena."},
    {"unused.mouse_camera", "Enable Mouse camera first.", "Activa antes Cámara con ratón."},
    {"unused.audio_off",
     "Audio output is disabled. Remove CRAFTED_AUDIO=0 from your environment or profile and restart.",
     "El audio está desactivado. Quita CRAFTED_AUDIO=0 del entorno o del perfil y reinicia."},
    {"unused.fsr_bilinear", "Not used: the upscaler is bilinear.", "Sin efecto: el reescalado es bilineal."},
    {"unused.fsr_dlss", "Not used: DLSS does not sharpen.", "Sin efecto: DLSS no aplica nitidez."},

    // ---- dynamic value pieces built by settings_model.c settings_row_text
    {"fmt.custom_prefix", "Custom (", "Personalizado ("},
    {"fmt.display_prefix", "Display (", "Pantalla ("},
    {"fmt.on_now_prefix", "On, now ", "Sí, ahora "},
    {"fmt.using_fsr1_tail", " (using FSR 1)", " (usa FSR 1)"},
    {"fmt.latest_ready_tail", " (latest ready)", " (la última lista)"},
    {"fmt.unavailable", "(unavailable)", "(no disponible)"},
    {"fmt.unavailable_tail", " (unavailable)", " (no disponible)"},
    {"fmt.got", "%s (got %s)", "%s (se obtuvo %s)"},

    // ---- error panels
    {"err.device_lost.title", "Graphics device lost", "Se perdió el dispositivo gráfico"},
    {"err.device_lost.body",
     "The graphics driver stopped responding (VK_ERROR_DEVICE_LOST). Try lowering the resolution or graphics preset, "
     "or launch with Safe Display enabled. Diagnostic details were written to the log.",
     "El controlador gráfico dejó de responder (VK_ERROR_DEVICE_LOST). Prueba a bajar la resolución o el preajuste "
     "gráfico, o inicia con Pantalla segura activada. Los detalles de diagnóstico se guardaron en el registro."},
};

static inline int locale_entry_count(void) { return (int)(sizeof locale_table / sizeof locale_table[0]); }
static inline const LocaleEntry *locale_entry_at(int i) {
    return i >= 0 && i < locale_entry_count() ? &locale_table[i] : NULL;
}

// 1 when tag is Spanish ("es", "es-ES", "es-419", "es_MX", any case).
static inline int locale_is_spanish_tag(const char *tag) {
    if (!tag) return 0;
    return (tag[0] == 'e' || tag[0] == 'E') && (tag[1] == 's' || tag[1] == 'S') &&
           (tag[2] == 0 || tag[2] == '-' || tag[2] == '_');
}

// The interface language from an explicit UI language (CRAFTED_UI_LANG), the game language (CRAFTED_LANG) and the
// operating system's UI language tag, in that order. Pure: tests and the launcher can call it without cfg state.
static inline int locale_resolve(const char *ui_lang, const char *game_lang, const char *os_tag) {
    if (ui_lang && *ui_lang && !cfg_ci_eq(ui_lang, "auto")) {
        const char *ui = cfg_ui_lang_canonical(ui_lang);
        if (!strcmp(ui, "es")) return LOCALE_ES;
        if (!strcmp(ui, "en")) return LOCALE_EN;
    }
    if (game_lang && *game_lang && !cfg_ci_eq(game_lang, "auto"))
        return locale_is_spanish_tag(game_lang) ? LOCALE_ES : LOCALE_EN;
    return locale_is_spanish_tag(os_tag) ? LOCALE_ES : LOCALE_EN;
}

// The live interface language of this process (see the top of the file). Safe to call on every paint.
static inline int locale_lang(void) {
    return locale_resolve(cfg_value("CRAFTED_UI_LANG"), cfg_value("CRAFTED_LANG"), plat_ui_language());
}

static inline const char *locale_language_code(void) { return locale_lang() == LOCALE_ES ? "es" : "en"; }

static inline const LocaleEntry *locale_find_key(const char *key) {
    if (!key) return NULL;
    for (int i = 0; i < locale_entry_count(); i++)
        if (!strcmp(locale_table[i].key, key)) return &locale_table[i];
    return NULL;
}

static inline const LocaleEntry *locale_find_en(const char *en) {
    if (!en) return NULL;
    for (int i = 0; i < locale_entry_count(); i++)
        if (!strcmp(locale_table[i].en, en)) return &locale_table[i];
    return NULL;
}

// The entry's text in lang; Spanish falls back to English, an entry without text to fallback.
static inline const char *locale_pick(const LocaleEntry *e, int lang, const char *fallback) {
    if (!e) return fallback;
    if (lang == LOCALE_ES && e->es && *e->es) return e->es;
    if (e->en && *e->en) return e->en;
    return fallback ? fallback : (e->key ? e->key : "");
}

// Keyed lookup in lang; fallback (English) when the key is missing from the table, else the key itself.
static inline const char *locale_t_in(int lang, const char *key, const char *fallback) {
    const LocaleEntry *e = locale_find_key(key);
    if (e) return locale_pick(e, lang, fallback ? fallback : key);
    if (fallback) return fallback;
    return key ? key : "";
}

static inline const char *locale_t(const char *key) { return locale_t_in(locale_lang(), key, NULL); }

// Lookup by the schema's or model's English literal in lang; unknown text is returned unchanged.
static inline const char *locale_en_in(int lang, const char *en) {
    if (!en) return "";
    const LocaleEntry *e = locale_find_en(en);
    return e ? locale_pick(e, lang, en) : en;
}

static inline const char *locale_en(const char *en) { return locale_en_in(locale_lang(), en); }

// Help text of a setting key ("CRAFTED_GLYPHS" -> "help.GLYPHS"). English fallback when the key has no entry.
static inline const char *locale_help_in(int lang, const char *cfg_key, const char *fallback_en) {
    char key[72];
    if (cfg_key) {
        const char *name = !strncmp(cfg_key, "CRAFTED_", 8) ? cfg_key + 8 : cfg_key;
        snprintf(key, sizeof key, "help.%s", name);
        const LocaleEntry *e = locale_find_key(key);
        if (e) return locale_pick(e, lang, fallback_en);
    }
    if (fallback_en) return fallback_en;
    return lang == LOCALE_ES ? NULL : "";
}

static inline const char *locale_help(const char *cfg_key, const char *fallback_en) {
    return locale_help_in(locale_lang(), cfg_key, fallback_en);
}

// A row's value as settings_model.c settings_row_text builds it, translated into lang. Dynamic states keep their
// numbers and translate the words and choice names around them ("On, now 75%", "Custom (117 FPS)", "Fullscreen (got
// Borderless)", "3 (unavailable)"). English returns v unchanged.
static inline const char *locale_value_in(const char *v, char *buf, size_t cap, int lang) {
    if (!v) v = "";
    if (lang != LOCALE_ES) return v;
    size_t n = strlen(v);

    static const char *const heads[] = {"fmt.on_now_prefix", "fmt.custom_prefix", "fmt.display_prefix"};
    for (unsigned i = 0; i < sizeof heads / sizeof *heads; i++) {
        const LocaleEntry *e = locale_find_key(heads[i]);
        size_t h = e ? strlen(e->en) : 0;
        if (h && !strncmp(v, e->en, h)) {
            snprintf(buf, cap, "%s%s", locale_pick(e, LOCALE_ES, e->en), v + h);
            return buf;
        }
    }
    static const char *const tails[] = {"fmt.using_fsr1_tail", "fmt.latest_ready_tail", "fmt.unavailable_tail"};
    for (unsigned i = 0; i < sizeof tails / sizeof *tails; i++) {
        const LocaleEntry *e = locale_find_key(tails[i]);
        size_t t = e ? strlen(e->en) : 0;
        if (t && n > t && !strcmp(v + n - t, e->en)) {
            char name[96];
            snprintf(name, sizeof name, "%.*s", (int)(n - t), v);
            snprintf(buf, cap, "%s%s", locale_en_in(LOCALE_ES, name), locale_pick(e, LOCALE_ES, e->en));
            return buf;
        }
    }
    const char *got = strstr(v, " (got ");
    if (got && n && v[n - 1] == ')') {
        const LocaleEntry *g = locale_find_key("fmt.got");
        char asked[96], given[96];
        snprintf(asked, sizeof asked, "%.*s", (int)(got - v), v);
        snprintf(given, sizeof given, "%.*s", (int)(v + n - 1 - (got + 6)), got + 6);
        snprintf(buf, cap, locale_pick(g, LOCALE_ES, "%s (got %s)"), locale_en_in(LOCALE_ES, asked),
                 locale_en_in(LOCALE_ES, given));
        return buf;
    }
    const LocaleEntry *e = locale_find_en(v);
    return e ? locale_pick(e, LOCALE_ES, v) : v;
}

static inline const char *locale_value(const char *v, char *buf, size_t cap) {
    return locale_value_in(v, buf, cap, locale_lang());
}
