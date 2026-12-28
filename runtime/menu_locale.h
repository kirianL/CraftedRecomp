// Spanish text for the PC Settings page (settings_page.c), the quit panel (menu.c) and the PC Settings button's label
// (game_settings.c), which follow the game's language (ov_language): Spanish for es and es-419, English otherwise. The
// strings are UTF-8 with their accents for the game's font; the quit panel's font is ASCII, so menu.c draws them
// through menu_ascii. Profile keys, input names and screenshot names stay as they are; a missing string falls back to English.
#pragma once
#include <stdio.h>
#include <string.h>
#include "game_profile.h"
#include "ov.h"

static inline int menu_spanish(void) { return !strncmp(ov_language(), "es", 2); }

static inline const char *menu_label(const char *name) {
    if (!menu_spanish()) return name;
    static const struct { const char *en, *es; } labels[] = {
        {"Resume", "Continuar"}, {"Quit game", "Salir del juego"}, {"PC Settings", "Ajustes del PC"},
        {"Also in Options > PC Settings", "También en Opciones > Ajustes del PC"},
        {"PC Settings is open in Options", "Ajustes del PC está abierto en Opciones"},
        {"Restart to apply", "Reinicia para aplicar"},
        {"Display", "Pantalla"}, {"Graphics", "Gráficos"}, {"Audio", "Audio"}, {"Controls", "Controles"},
        {"Map controls", "Asignar botones"},
        {"Console mode", "Modo de consola"}, {"Text language", "Idioma del texto"},
        {"Run in background", "Jugar en segundo plano"}, {"Gamepad in background", "Mando en segundo plano"},
        {"FPS overlay", "Mostrar FPS"}, {"Window mode", "Modo de ventana"}, {"Game aspect", "Formato del juego"},
        {"Camera width", "Ancho de cámara"},
        {"Graphics preset", "Preajuste gráfico"},
        {"Picture fit", "Ajuste de imagen"}, {"Window size", "Resolución"}, {"Frame limit", "Límite de FPS"},
        {"VSync", "Sincronización vertical"}, {"Dynamic resolution", "Resolución dinámica"},
        {"Upscaler", "Reescalado"}, {"FSR sharpness", "Nitidez FSR"},
        {"Anisotropic filtering", "Filtro anisotrópico"}, {"3D render scale", "Escala 3D"},
        {"Brightness", "Brillo"}, {"Saturation", "Saturación"}, {"Depth of field", "Profundidad de campo"},
        {"Anti-aliasing", "Antialiasing"}, {"Shadows", "Sombras"}, {"Bloom", "Resplandor"},
        {"Master volume", "Volumen general"},
        {"Mute in background", "Silencio al salir"}, {"Game mix", "Audio del juego"}, {"Music", "Música"},
        {"Voices", "Voces"}, {"Effects", "Efectos"}, {"Movie mix", "Audio de videos"},
        {"Output device", "Salida de audio"}, {"Rumble", "Vibración"},
        {"Left stick dead zone", "Zona muerta izquierda"}, {"Right stick dead zone", "Zona muerta derecha"},
        {"Invert right stick X", "Invertir eje X derecho"}, {"Invert right stick Y", "Invertir eje Y derecho"},
        {"Controller", "Mando activo"}, {"Right stick speed", "Velocidad palanca der."},
        {"Mouse camera", "Cámara con ratón"}, {"Mouse sensitivity", "Sensibilidad del ratón"},
        {"Button glyphs", "Iconos de botones"},
        {"Restore defaults", "Restablecer valores"}, {"Reset all bindings", "Restablecer botones"},
        {"Keyboard", "Teclado"}, {"Gamepad", "Mando"}, {"Apply", "Aplicar"}, {"Back", "Volver"},
        {"Confirm", "Confirmar"}, {"Tab", "Pestaña"}, {"Discard", "Descartar"}, {"Keep editing", "Seguir editando"}, {"Apply again", "Aplicar de nuevo"},
        {"Apply your changes?", "¿Aplicar los cambios?"}, {"Could not apply", "No se pudo aplicar"},
        {"OK", "Aceptar"}, {"Keep", "Conservar"}, {"Revert", "Deshacer"}, {"Clear", "Borrar"},
        {"Keep display settings?", "¿Conservar los ajustes de pantalla?"},
        {"The window could not switch modes. Try another mode or size. Your changes are still waiting.",
         "La ventana no pudo cambiar de modo. Prueba otro modo u otro tamaño. Tus cambios siguen pendientes."},
        {"Could not save settings.ini. Check the profile folder and its permissions, then apply again. "
         "Your changes are still waiting.",
         "No se pudo guardar settings.ini. Revisa la carpeta del perfil y sus permisos y vuelve a aplicar. "
         "Tus cambios siguen pendientes."},
        {"Open", "Abrir"}, {"On", "Sí"}, {"Off", "No"}, {"Full", "Completa"}, {"Native", "Nativa"},
        {"Muted", "Silencio"}, {"Auto", "Automático"},
        {"Xbox", "Xbox"}, {"DualSense", "DualSense"}, {"Switch", "Switch"}, {"Steam Deck", "Steam Deck"},
        {"Generic", "Genérico"},
        {"Windowed", "Ventana"}, {"Borderless", "Sin bordes"}, {"Fullscreen", "Pantalla completa"},
        {"Fit", "Ajustar"}, {"Stretch", "Estirar"}, {"Fast", "Rápida"}, {"Unlimited", "Sin límite"},
        {"Handheld", "Portátil"}, {"Docked", "Base"}, {"Low", "Baja"}, {"Normal", "Normal"}, {"Strong", "Fuerte"},
        {"Balanced", "Equilibrado"}, {"High", "Alto"}, {"Ultra", "Ultra"}, {"Custom", "Personalizado"},
        {"Window", "Ventana"}, {"Game", "Juego"}, {"Change", "Cambiar"}, {"Restore", "Restablecer"},
        {"English (US)", "Inglés (EE. UU.)"}, {"English (UK)", "Inglés (Reino Unido)"}, {"Japanese", "Japonés"},
        {"French", "Francés"}, {"French (Canada)", "Francés (Canadá)"}, {"German", "Alemán"}, {"Spanish", "Español"},
        {"Spanish (Latin America)", "Español (Latinoamérica)"}, {"Italian", "Italiano"}, {"Dutch", "Neerlandés"},
        {"Portuguese (Brazil)", "Portugués (Brasil)"}, {"Russian", "Ruso"}, {"Korean", "Coreano"},
        {"Chinese (simplified)", "Chino (simplificado)"}, {"Chinese (traditional)", "Chino (tradicional)"},
        {"Unlock areas", "Desbloquear zonas"}, {"Warp", "Viajar"}, {"Save position", "Guardar posición"},
        {"Return to saved", "Volver a la posición"}, {"Move up", "Subir"}, {"Debug", "Depuración"},
        // settings_model.c settings_row_unused: why a row has no effect
        {"Controlled by the environment.", "Lo controla el entorno."},
        {"Borderless fills your monitor. Choose Windowed or Fullscreen to set a size.",
         "Sin bordes ocupa todo el monitor. Elige Ventana o Pantalla completa para fijar un tamaño."},
        {"Turn on Run in background to control the game while another window has focus.",
         "Activa Jugar en segundo plano para controlar el juego desde otra ventana."},
        {"The CRAFTED_RENDER_SCALE test override controls the scene.",
         "La variable de prueba CRAFTED_RENDER_SCALE controla la escena."},
        {"Enable Mouse camera first.", "Activa antes Cámara con ratón."},
        {"Audio output is disabled. Remove CRAFTED_AUDIO=0 from your environment or profile and restart.",
         "El audio está desactivado. Quita CRAFTED_AUDIO=0 del entorno o del perfil y reinicia."},
        {"Not used: the upscaler is bilinear.", "Sin efecto: el reescalado es bilineal."},
        {"Not used: DLSS does not sharpen.", "Sin efecto: DLSS no aplica nitidez."},
        // settings_schema.c: the help of the action rows
        {"Stages this group's default values. Map controls has its own reset. Takes effect on Apply.",
         "Prepara los valores por defecto de este grupo. Asignar botones tiene su propio restablecimiento. Se aplica con "
         "Aplicar."},
        {"Choose a Switch button or stick direction, then assign your own keys or gamepad buttons.",
         "Elige un botón o una dirección de palanca de Switch y asígnale tus teclas o botones del mando."},
        {"Stages the default keyboard and gamepad bindings. Stick settings and rumble stay as they are. Takes effect "
         "on Apply.",
         "Prepara las asignaciones por defecto de teclado y mando. Los ajustes de las palancas y la vibración no "
         "cambian. Se aplica con Aplicar."},
    };
    for (unsigned i = 0; i < sizeof labels / sizeof *labels; i++)
        if (!strcmp(labels[i].en, name)) return labels[i].es;
    return name;
}

// s with its accented letters as plain ones and ¿ ¡ left out, for the quit panel's ASCII font (a few buffers in turn,
// for the window thread only).
static inline const char *menu_ascii(const char *s) {
    static char buf[4][512];
    static int next;
    char *o = buf[next++ & 3];
    size_t k = 0;
    for (const unsigned char *q = (const unsigned char *)s; *q && k + 1 < sizeof buf[0]; q++) {
        if (*q == 0xc2 && (q[1] == 0xbf || q[1] == 0xa1)) { q++; continue; }   // ¿ ¡
        if (*q == 0xc3 && q[1]) {
            static const char from[] = "\xa1\xa9\xad\xb3\xba\xb1\xbc\x81\x89\x8d\x93\x9a\x91\x9c", to[] = "aeiounuAEIOUNU";
            const char *f = strchr(from, (char)q[1]);
            o[k++] = f ? to[f - from] : '?';
            q++;
            continue;
        }
        o[k++] = (char)*q;
    }
    o[k] = 0;
    return o;
}

// A row's value as settings_model.c settings_row_text builds it, which may add live state to a choice's name ("On, now
// 75%", "Custom (117 FPS)", "FSR 3.1 (using FSR 1)"): the name and the added words in Spanish, in buf.
static inline const char *menu_value(const char *v, char *buf, size_t cap) {
    if (!menu_spanish()) return v;
    static const struct { const char *en, *es; } heads[] = {
        {"On, now ", "Sí, ahora "}, {"Custom (", "Personalizado ("}, {"Display (", "Pantalla ("},
    }, tails[] = {
        {" (using FSR 1)", " (usa FSR 1)"}, {" (latest ready)", " (la última lista)"},
    };
    size_t n = strlen(v);
    for (unsigned i = 0; i < sizeof heads / sizeof *heads; i++)
        if (!strncmp(v, heads[i].en, strlen(heads[i].en))) {
            snprintf(buf, cap, "%s%s", heads[i].es, v + strlen(heads[i].en));
            return buf;
        }
    for (unsigned i = 0; i < sizeof tails / sizeof *tails; i++) {
        size_t t = strlen(tails[i].en);
        if (n > t && !strcmp(v + n - t, tails[i].en)) {
            char name[64];
            snprintf(name, sizeof name, "%.*s", (int)(n - t), v);
            snprintf(buf, cap, "%s%s", menu_label(name), tails[i].es);
            return buf;
        }
    }
    const char *got = strstr(v, " (got ");
    if (got && n && v[n - 1] == ')') {   // "<asked> (got <given>)"
        char asked[64], given[64];
        snprintf(asked, sizeof asked, "%.*s", (int)(got - v), v);
        snprintf(given, sizeof given, "%.*s", (int)(v + n - 1 - (got + 6)), got + 6);
        snprintf(buf, cap, "%s (se obtuvo %s)", menu_label(asked), menu_label(given));
        return buf;
    }
    return menu_label(v);
}

static inline const char *menu_help(const char *key, const char *fallback) {
    if (!menu_spanish()) return fallback;
    static const struct { const char *key, *help; } help[] = {
        {"OPERATION_MODE", "Si el juego funciona como en una consola en base o portátil. Se aplica al reiniciar."},
        {"LANG", "Idioma del texto del juego. Auto usa el idioma del sistema. Se aplica al reiniciar."},
        {"ASSUME_FOCUS", "Desactivado pausa el juego y las cargas hasta que vuelvas a la ventana."},
        {"BACKGROUND_INPUT", "Permite usar el mando en segundo plano. El teclado solo funciona en la ventana activa."},
        {"FPS_OVERLAY", "Muestra los FPS y el tiempo medio de cada fotograma."},
        {"WINDOW_MODE", "Sin bordes usa el escritorio. Pantalla completa usa la resolución más cercana. F11 alterna. "
                        "Confirmas el modo nuevo en 15 segundos."},
        {"GAME_ASPECT", "Los formatos anchos muestran mas a los lados. Se aplica al reiniciar."},
        {"CAMERA_WIDTH", "Amplia o reduce el campo horizontal de la camara. 100% coincide con la vista 16:9; los "
                         "valores altos muestran mas a los lados."},
        {"ASPECT", "Ajustar conserva las proporciones. Estirar llena la pantalla."},
        {"WINDOW_SIZE", "Tamaño de la ventana o resolución de pantalla completa. Confirmas el cambio en 15 segundos."},
        {"FPS_LIMIT", "Pantalla sigue la frecuencia del monitor hasta 240 FPS. Otros limites se escriben en "
                      "settings.ini o en el lanzador. Más de 60 FPS es experimental y puede causar fallos."},
        {"VK_PRESENT", "Rápida descarta cuadros sobrantes. Activada espera al monitor. Desactivada puede causar cortes "
                       "en la imagen."},
        {"DYNAMIC_RES", "Desactivado mantiene fija la resolución interna 3D durante el juego y desactiva la "
                        "resolución dinámica del motor. Activado sigue el comportamiento de Switch."},
        {"AA", "SMAA 1x suaviza los bordes con poco coste. FXAA es más económico y suave. Desactivado no aplica "
               "antialiasing."},
        {"SHADOWS", "Activa o desactiva las sombras dinámicas de la escena."},
        {"BLOOM", "Añade un resplandor suave alrededor de luces y brillos."},
        {"UPSCALER", "FSR 3.1 y DLSS son experimentales. DLSS requiere una RTX y la biblioteca de NVIDIA. Si fallan "
                     "se usa FSR 1."},
        {"FSR_SHARPNESS", "Ajusta la nitidez de FSR. Cero desactiva el filtro."},
        {"ANISO", "Mejora las texturas vistas en ángulo. Se aplica al reiniciar."},
        {"PRESET", "Ajusta a la vez la escala 3D, el reescalado, el antialiasing, la profundidad de campo, las sombras, "
                   "el resplandor y la resolución dinámica. Pasa a Personalizado si cambias uno de esos ajustes. Se "
                   "aplica con Aplicar."},
        {"SCENE_SCALE", "Ajusta la resolución 3D sin cambiar la interfaz, de 50% a 200%. Es el límite superior de la "
                        "resolución dinámica."},
        {"BRIGHTNESS", "El brillo original es 100%."}, {"SATURATION", "Cero elimina el color. El original es 100%."},
        {"DOF", "No desactiva el desenfoque para una imagen más nítida y más rendimiento. Nativa mantiene la escala "
                "de Switch. Completa escala el desenfoque con la resolución."},
        {"VOLUME", "Ajusta todo el sonido del juego."}, {"BACKGROUND_MUTE", "Silencia al cambiar de ventana."},
        {"MUSIC_VOLUME", "Ajusta la música del juego. Los videos tienen su propio volumen."},
        {"VOICE_VOLUME", "Ajusta los diálogos. Los sonidos de criaturas se controlan en Efectos."},
        {"EFFECTS_VOLUME", "Ajusta acciones, ambiente, criaturas e interfaz."},
        {"GAME_VOLUME", "Controla la mezcla de música, voces y efectos."},
        {"MOVIE_VOLUME", "Ajusta el audio separado de los videos."},
        {"OUTPUT_DEVICE", "Auto sigue al sistema. El dispositivo elegido se usa al reiniciar."},
        {"RUMBLE", "Ajusta la intensidad de la vibración."},
        {"CONTROLLER", "Selecciona el mando por su número de conexión."},
        {"LEFT_DEADZONE", "Sube este valor si el personaje se mueve al soltar la palanca."},
        {"RIGHT_DEADZONE", "Sube este valor si la camara gira al soltar la palanca."},
        {"INVERT_RIGHT_X", "Invierte izquierda y derecha en la palanca derecha y sus teclas."},
        {"INVERT_RIGHT_Y", "Invierte arriba y abajo en la palanca derecha y sus teclas."},
        {"STICK_SENSITIVITY", "Ajusta la respuesta de la palanca derecha."},
        {"MOUSE_CAMERA", "Mantén el botón derecho del ratón para girar la cámara."},
        {"MOUSE_SENSITIVITY", "Ajusta la respuesta del ratón."},
        {"GLYPHS", "Elige los iconos de los botones que se ven en pantalla. Automático sigue al mando conectado; "
                   "Switch mantiene los iconos originales. Se aplica con Aplicar."},
    };
    for (unsigned i = 0; i < sizeof help / sizeof *help; i++)
        if (!strcmp(help[i].key, key + 8)) return help[i].help;
    return fallback;
}
