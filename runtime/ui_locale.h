// The unified string table of the CraftedRecomp interface (F1 panel, game-side pages and launcher), in English (en),
// Spanish (es), French (fr), German (de), Italian (it) and Brazilian Portuguese (pt_br). Every entry has a stable key
// and its text in every language (UTF-8 with accents). A translation that is missing or empty falls back to English; an
// unknown key falls back to the English text the caller passed, or to the key itself.
//
// The table is header-only on purpose: the runtime build, the launcher build and the host-only tests pick it up without
// any extra translation unit. Lookups are linear over a few hundred entries, which is nothing for a painted panel.
//
// Active interface language (locale_lang): CRAFTED_UI_LANG (auto, en, es, fr, de, it, pt-br) wins when set to a known
// language. Otherwise CRAFTED_LANG decides: es* shows Spanish, fr* French, de* German, it* Italian, pt* Brazilian
// Portuguese, and any other explicit game language shows English. Last, auto (the default) follows the operating
// system's UI language through plat_ui_language(). The value is read on each call, so changing it in the F1 panel
// switches the interface as soon as Apply saves it.
#pragma once
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "cfg.h"

// platform/platform.h declares many host symbols with the runtime's types; the launcher has its own declarations for
// some of them, so only the one function the language resolver needs is declared here.
const char *plat_ui_language(void);

enum {
    LOCALE_EN = 0,
    LOCALE_ES = 1,
    LOCALE_FR = 2,
    LOCALE_DE = 3,
    LOCALE_IT = 4,
    LOCALE_PT_BR = 5,
    LOCALE_COUNT = 6,
};

typedef struct {
    const char *key;
    const char *en;
    const char *es;
    const char *fr;
    const char *de;
    const char *it;
    const char *pt_br;
} LocaleEntry;

static const LocaleEntry locale_table[] = {
    // ---- F1 panel: quit panel, headers, bars and prompts
    {"ui.quit.resume", "Resume", "Continuar",
     "Reprendre", "Fortsetzen", "Riprendi", "Continuar"},
    {"ui.pc_settings", "PC Settings", "Ajustes del PC",
     "Paramètres PC", "PC-Einstellungen", "Impostazioni PC", "Ajustes do PC"},
    {"ui.quit.quit", "Quit game", "Salir del juego",
     "Quitter le jeu", "Spiel beenden", "Esci dal gioco", "Sair do jogo"},
    {"ui.restart_to_apply", "Restart to apply", "Reinicia para aplicar",
     "Relancez pour appliquer", "Neustart zum Übernehmen", "Riavvia per applicare", "Reinicie para aplicar"},
    {"ui.restart_marker", "restart", "reiniciar",
     "relancer", "Neustart", "riavvia", "reiniciar"},
    {"ui.options.also", "Also in Options > PC Settings", "También en Opciones > Ajustes del PC",
     "Aussi dans Options > Paramètres PC", "Auch in Optionen > PC-Einstellungen",
     "Anche in Opzioni > Impostazioni PC", "Também em Opções > Ajustes do PC"},
    {"ui.options.open", "PC Settings is open in Options", "Ajustes del PC está abierto en Opciones",
     "Paramètres PC est ouvert dans Options", "PC-Einstellungen ist in Optionen geöffnet",
     "Impostazioni PC è aperto in Opzioni", "Ajustes do PC está aberto em Opções"},

    // ---- F1 panel: Map controls page
    {"ui.map.keyboard", "Keyboard", "Teclado",
     "Clavier", "Tastatur", "Tastiera", "Teclado"},
    {"ui.map.gamepad", "Gamepad", "Mando",
     "Manette", "Gamepad", "Controller", "Controle"},
    {"ui.map.press_key", "Press a key", "Pulsa una tecla",
     "Appuyez sur une touche", "Taste drücken", "Premi un tasto", "Pressione uma tecla"},
    {"ui.map.press_button", "Press a button", "Pulsa un botón",
     "Appuyez sur un bouton", "Taste drücken", "Premi un pulsante", "Pressione um botão"},
    {"ui.map.lstick", "L Stick", "Palanca izq.",
     "Stick G", "L-Stick", "Stick S", "Analógico esq."},
    {"ui.map.rstick", "R Stick", "Palanca der.",
     "Stick D", "R-Stick", "Stick D", "Analógico dir."},
    {"ui.map.press_key_for", "Press the key for %s. Escape cancels.",
     "Pulsa la tecla para %s. Escape cancela.",
     "Appuyez sur la touche pour %s. Échap annule.",
     "Taste für %s drücken. Esc bricht ab.",
     "Premi il tasto per %s. Esc annulla.",
     "Pressione a tecla para %s. Esc cancela."},
    {"ui.map.press_button_for", "Press the gamepad button or trigger for %s. Escape cancels.",
     "Pulsa el botón o gatillo del mando para %s. Escape cancela.",
     "Appuyez sur le bouton ou la gâchette de la manette pour %s. Échap annule.",
     "Gamepad-Taste oder -Trigger für %s drücken. Esc bricht ab.",
     "Premi il pulsante o il grilletto del controller per %s. Esc annulla.",
     "Pressione o botão ou gatilho do controle para %s. Esc cancela."},
    {"ui.map.locked", "That input is locked to another action by an environment variable. Choose a different input.",
     "Una variable de entorno tiene esa entrada asignada a otra acción. Elige otra entrada.",
     "Cette entrée est réservée à une autre action par une variable d'environnement. Choisissez une autre entrée.",
     "Diese Eingabe ist durch eine Umgebungsvariable an eine andere Aktion gebunden. Wähle eine andere Eingabe.",
     "Questo input è bloccato su un'altra azione da una variabile d'ambiente. Scegli un altro input.",
     "Essa entrada está reservada a outra ação por uma variável de ambiente. Escolha outra entrada."},
    {"ui.map.hint", "Left / Right pick a column. %s, then press the new key or button. %s or Delete clears.%s",
     "Izquierda / Derecha eligen una columna. %s y luego pulsa la nueva tecla o botón. %s o Supr borra.%s",
     "Gauche / Droite choisissent une colonne. %s, puis appuyez sur la nouvelle touche ou le bouton. %s ou Suppr efface.%s",
     "Links / Rechts wählen eine Spalte. %s, dann die neue Taste oder den Button drücken. %s oder Entf löscht.%s",
     "Sinistra / Destra scelgono una colonna. %s, poi premi il nuovo tasto o pulsante. %s o Canc elimina.%s",
     "Esquerda / Direita escolhem uma coluna. %s e pressione a nova tecla ou botão. %s ou Delete limpa.%s"},
    {"ui.map.hint_pad_always", " The gamepad's stick always works.", " La palanca del mando siempre funciona.",
     " Le stick de la manette fonctionne toujours.", " Der Gamepad-Stick funktioniert immer.",
     " Lo stick del controller funziona sempre.", " O analógico do controle sempre funciona."},
    {"ui.help.env_override", "%s is set in the environment, which wins over this page.",
     "%s está definido en el entorno y tiene prioridad sobre esta página.",
     "%s est défini dans l'environnement, prioritaire sur cette page.",
     "%s ist in der Umgebung gesetzt und hat Vorrang vor dieser Seite.",
     "%s è impostato nell'ambiente e ha priorità su questa pagina.",
     "%s está definido no ambiente e tem prioridade sobre esta página."},
    {"ui.help.saved_restart",
     "Saved. The game uses this value from its next start: quit the game and start it again.",
     "Guardado. El juego usa este valor desde su próximo inicio: cierra el juego y vuelve a abrirlo.",
     "Enregistré. Le jeu utilisera cette valeur au prochain démarrage : quittez le jeu et relancez-le.",
     "Gespeichert. Das Spiel nutzt diesen Wert ab dem nächsten Start: beende das Spiel und starte es neu.",
     "Salvato. Il gioco userà questo valore dal prossimo avvio: chiudi il gioco e riavvialo.",
     "Salvo. O jogo usa este valor na próxima inicialização: saia do jogo e abra-o novamente."},
    {"ui.help.apply_row",
     "Saves the changed values (in yellow) of every tab to settings.ini in the profile folder and puts them in effect. "
     "Rows marked for the next start need a restart.",
     "Guarda los valores cambiados (en amarillo) de todas las pestañas en settings.ini dentro de la carpeta del perfil "
     "y los aplica. Las filas marcadas para el próximo inicio necesitan reiniciar.",
     "Enregistre les valeurs modifiées (en jaune) de tous les onglets dans settings.ini du dossier de profil et les "
     "applique. Les lignes marquées pour le prochain démarrage nécessitent un redémarrage.",
     "Speichert die geänderten Werte (gelb) aller Registerkarten in settings.ini im Profilordner und übernimmt sie. "
     "Für den nächsten Start markierte Zeilen erfordern einen Neustart.",
     "Salva i valori modificati (in giallo) di tutte le schede in settings.ini nella cartella del profilo e li applica. "
     "Le righe contrassegnate per il prossimo avvio richiedono un riavvio.",
     "Salva os valores alterados (em amarelo) de todas as abas em settings.ini na pasta do perfil e os aplica. "
     "As linhas marcadas para a próxima inicialização exigem reinício."},

    // ---- F1 panel: button bar and prompts
    {"ui.bar.keep", "Keep", "Conservar",
     "Garder", "Behalten", "Mantieni", "Manter"},
    {"ui.bar.revert", "Revert", "Deshacer",
     "Annuler", "Zurücksetzen", "Ripristina", "Reverter"},
    {"ui.bar.confirm", "Confirm", "Confirmar",
     "Confirmer", "Bestätigen", "Conferma", "Confirmar"},
    {"ui.bar.back", "Back", "Volver",
     "Retour", "Zurück", "Indietro", "Voltar"},
    {"ui.bar.keep_editing", "Keep editing", "Seguir editando",
     "Continuer l'édition", "Weiter bearbeiten", "Continua a modificare", "Continuar editando"},
    {"ui.bar.ok", "OK", "Aceptar",
     "OK", "OK", "OK", "OK"},
    {"ui.bar.tab", "Tab", "Pestaña",
     "Onglet", "Tab", "Scheda", "Aba"},
    {"ui.prompt.keep_display", "Keep display settings?", "¿Conservar los ajustes de pantalla?",
     "Garder les paramètres d'affichage ?", "Anzeigeeinstellungen behalten?",
     "Mantieni le impostazioni video?", "Manter ajustes de exibição?"},
    {"ui.prompt.reverting", "Reverting in %u seconds", "Se restaura en %u segundos",
     "Retour dans %u secondes", "Zurücksetzen in %u Sekunden",
     "Ripristino tra %u secondi", "Revertendo em %u segundos"},
    {"ui.prompt.apply_changes", "Apply your changes?", "¿Aplicar los cambios?",
     "Appliquer vos modifications ?", "Änderungen übernehmen?",
     "Applicare le modifiche?", "Aplicar suas alterações?"},
    {"ui.prompt.not_applied_one", "%d change not applied", "%d cambio sin aplicar",
     "%d modification non appliquée", "%d Änderung nicht übernommen",
     "%d modifica non applicata", "%d alteração não aplicada"},
    {"ui.prompt.not_applied_many", "%d changes not applied", "%d cambios sin aplicar",
     "%d modifications non appliquées", "%d Änderungen nicht übernommen",
     "%d modifiche non applicate", "%d alterações não aplicadas"},
    {"ui.apply", "Apply", "Aplicar",
     "Appliquer", "Übernehmen", "Applica", "Aplicar"},
    {"ui.apply_one", "Apply (%d change)", "Aplicar (%d cambio)",
     "Appliquer (%d modification)", "Übernehmen (%d Änderung)",
     "Applica (%d modifica)", "Aplicar (%d alteração)"},
    {"ui.apply_many", "Apply (%d changes)", "Aplicar (%d cambios)",
     "Appliquer (%d modifications)", "Übernehmen (%d Änderungen)",
     "Applica (%d modifiche)", "Aplicar (%d alterações)"},
    {"ui.prompt.discard", "Discard", "Descartar",
     "Abandonner", "Verwerfen", "Scarta", "Descartar"},
    {"ui.prompt.could_not_apply", "Could not apply", "No se pudo aplicar",
     "Échec de l'application", "Übernehmen fehlgeschlagen",
     "Applicazione non riuscita", "Não foi possível aplicar"},
    {"ui.prompt.mode_failed",
     "The window could not switch modes. Try another mode or size. Your changes are still waiting.",
     "La ventana no pudo cambiar de modo. Prueba otro modo u otro tamaño. Tus cambios siguen pendientes.",
     "La fenêtre n'a pas pu changer de mode. Essayez un autre mode ou une autre taille. Vos modifications sont "
     "toujours en attente.",
     "Das Fenster konnte den Modus nicht wechseln. Versuche einen anderen Modus oder eine andere Größe. Deine "
     "Änderungen warten noch.",
     "La finestra non ha potuto cambiare modalità. Prova un'altra modalità o dimensione. Le modifiche sono ancora in "
     "attesa.",
     "A janela não conseguiu mudar de modo. Tente outro modo ou tamanho. Suas alterações continuam pendentes."},
    {"ui.prompt.save_failed",
     "Could not save settings.ini. Check the profile folder and its permissions, then apply again. Your changes are "
     "still waiting.",
     "No se pudo guardar settings.ini. Revisa la carpeta del perfil y sus permisos y vuelve a aplicar. Tus cambios "
     "siguen pendientes.",
     "Impossible d'enregistrer settings.ini. Vérifiez le dossier de profil et ses autorisations, puis appliquez de "
     "nouveau. Vos modifications sont toujours en attente.",
     "settings.ini konnte nicht gespeichert werden. Prüfe den Profilordner und seine Berechtigungen und übernimm dann "
     "erneut. Deine Änderungen warten noch.",
     "Impossibile salvare settings.ini. Controlla la cartella del profilo e i relativi permessi, poi applica di nuovo. "
     "Le modifiche sono ancora in attesa.",
     "Não foi possível salvar settings.ini. Verifique a pasta do perfil e suas permissões e aplique novamente. Suas "
     "alterações continuam pendentes."},

    // ---- tabs and rows (matched by their English text from settings_schema.c)
    {"tab.display", "Display", "Pantalla",
     "Affichage", "Anzeige", "Schermo", "Exibição"},
    {"tab.graphics", "Graphics", "Gráficos",
     "Graphismes", "Grafik", "Grafica", "Gráficos"},
    {"tab.audio", "Audio", "Audio",
     "Audio", "Audio", "Audio", "Audio"},
    {"tab.controls", "Controls", "Controles",
     "Contrôles", "Steuerung", "Comandi", "Controles"},
    {"tab.general", "General", "General",
     "Général", "Allgemein", "Generale", "Geral"},
    {"tab.map_controls", "Map controls", "Asignar botones",
     "Assigner les touches", "Tastenbelegung", "Assegna comandi", "Mapear controles"},
    {"row.window_mode", "Window mode", "Modo de ventana",
     "Mode de fenêtre", "Fenstermodus", "Modalità finestra", "Modo de janela"},
    {"row.window_size", "Window size", "Resolución",
     "Taille de fenêtre", "Fenstergröße", "Dimensione finestra", "Tamanho da janela"},
    {"row.aspect", "Picture fit", "Ajuste de imagen",
     "Ajustement image", "Bildanpassung", "Adattamento immagine", "Ajuste de imagem"},
    {"row.game_aspect", "Game aspect", "Formato del juego",
     "Format du jeu", "Spielformat", "Proporzioni gioco", "Proporção do jogo"},
    {"row.frame_limit", "Frame limit", "Límite de FPS",
     "Limite d'images", "Bildrate-Limit", "Limite fotogrammi", "Limite de quadros"},
    {"row.vsync", "VSync", "VSync",
     "VSync", "VSync", "VSync", "VSync"},
    {"row.camera_width", "Camera width", "Ancho de cámara",
     "Largeur caméra", "Kamerabreite", "Ampiezza camera", "Largura da câmera"},
    {"row.restore_defaults", "Restore defaults", "Restablecer valores",
     "Valeurs par défaut", "Standard wiederherstellen", "Ripristina predefiniti", "Restaurar padrões"},
    {"row.graphics_preset", "Graphics preset", "Preajuste gráfico",
     "Préréglage graphique", "Grafik-Preset", "Profilo grafico", "Predefinição gráfica"},
    {"row.upscaler", "Upscaler", "Reescalado",
     "Mise à l'échelle", "Hochskalierung", "Upscaler", "Upscaler"},
    {"row.fsr_sharpness", "FSR sharpness", "Nitidez FSR",
     "Netteté FSR", "FSR-Schärfe", "Nitidezza FSR", "Nitidez FSR"},
    {"row.scene_scale", "3D render scale", "Escala 3D",
     "Échelle de rendu 3D", "3D-Renderskala", "Scala rendering 3D", "Escala de renderização 3D"},
    {"row.dynamic_res", "Dynamic resolution", "Resolución dinámica",
     "Résolution dynamique", "Dynamische Auflösung", "Risoluzione dinamica", "Resolução dinâmica"},
    {"row.aniso", "Anisotropic filtering", "Filtro anisotrópico",
     "Filtrage anisotrope", "Anisotrope Filterung", "Filtro anisotropo", "Filtragem anisotrópica"},
    {"row.brightness", "Brightness", "Brillo",
     "Luminosité", "Helligkeit", "Luminosità", "Brilho"},
    {"row.saturation", "Saturation", "Saturación",
     "Saturation", "Sättigung", "Saturazione", "Saturação"},
    {"row.sharpen", "Sharpening", "Nitidez",
     "Netteté", "Schärfung", "Nitidezza", "Nitidez"},
    {"row.vignette", "Vignette", "Viñeta",
     "Vignettage", "Vignette", "Vignettatura", "Vinheta"},
    {"row.dof", "Depth of field", "Profundidad de campo",
     "Profondeur de champ", "Tiefenschärfe", "Profondità di campo", "Profundidade de campo"},
    {"row.aa", "Anti-aliasing", "Antialiasing",
     "Anticrénelage", "Anti-Aliasing", "Antialiasing", "Anti-aliasing"},
    {"row.shadows", "Shadows", "Sombras",
     "Ombres", "Schatten", "Ombre", "Sombras"},
    {"row.bloom", "Bloom", "Resplandor",
     "Halo", "Bloom", "Bloom", "Bloom"},
    {"row.master_volume", "Master volume", "Volumen general",
     "Volume général", "Gesamtlautstärke", "Volume generale", "Volume geral"},
    {"row.game_mix", "Game mix", "Audio del juego",
     "Mixage du jeu", "Spiel-Mix", "Mix del gioco", "Mixagem do jogo"},
    {"row.music", "Music", "Música",
     "Musique", "Musik", "Musica", "Música"},
    {"row.voices", "Voices", "Voces",
     "Voix", "Stimmen", "Voci", "Vozes"},
    {"row.effects", "Effects", "Efectos",
     "Effets", "Effekte", "Effetti", "Efeitos"},
    {"row.movie_mix", "Movie mix", "Audio de videos",
     "Mixage des vidéos", "Film-Mix", "Mix dei video", "Mixagem de vídeos"},
    {"row.mute_background", "Mute in background", "Silenciar en segundo plano",
     "Muet en arrière-plan", "Im Hintergrund stumm", "Muto in background", "Mudo em segundo plano"},
    {"row.output_device", "Output device", "Salida de audio",
     "Périphérique de sortie", "Ausgabegerät", "Dispositivo di uscita", "Dispositivo de saída"},
    {"row.controller", "Controller", "Mando activo",
     "Manette active", "Aktiver Controller", "Controller attivo", "Controle ativo"},
    {"row.p2_input", "Player 2 input", "Entrada del jugador 2",
     "Entrée joueur 2", "Eingabe Spieler 2", "Input giocatore 2", "Entrada do jogador 2"},
    {"row.rumble", "Rumble", "Vibración",
     "Vibration", "Rumble", "Vibrazione", "Vibração"},
    {"row.hd_rumble", "HD rumble", "Vibración HD",
     "Vibration HD", "HD-Rumble", "Vibrazione HD", "Vibração HD"},
    {"row.left_deadzone", "Left stick dead zone", "Zona muerta izquierda",
     "Zone morte stick G", "Linker Stick Totzone", "Zona morta stick S", "Zona morta analógico esq."},
    {"row.right_deadzone", "Right stick dead zone", "Zona muerta derecha",
     "Zone morte stick D", "Rechter Stick Totzone", "Zona morta stick D", "Zona morta analógico dir."},
    {"row.invert_right_x", "Invert right stick X", "Invertir eje X derecho",
     "Inverser axe X stick D", "Rechten Stick X umkehren", "Inverti asse X stick D",
     "Inverter eixo X do analógico dir."},
    {"row.invert_right_y", "Invert right stick Y", "Invertir eje Y derecho",
     "Inverser axe Y stick D", "Rechten Stick Y umkehren", "Inverti asse Y stick D",
     "Inverter eixo Y do analógico dir."},
    {"row.stick_speed", "Right stick speed", "Velocidad palanca der.",
     "Vitesse stick D", "Geschwindigkeit rechter Stick", "Velocità stick D",
     "Velocidade do analógico dir."},
    {"row.mouse_camera", "Mouse camera", "Cámara con ratón",
     "Caméra à la souris", "Maus-Kamera", "Telecamera con mouse", "Câmera com mouse"},
    {"row.mouse_sensitivity", "Mouse sensitivity", "Sensibilidad del ratón",
     "Sensibilité souris", "Mausempfindlichkeit", "Sensibilità mouse", "Sensibilidade do mouse"},
    {"row.glyphs", "Button glyphs", "Iconos de botones",
     "Icônes de boutons", "Button-Symbole", "Icone dei pulsanti", "Ícones dos botões"},
    {"row.map_reset", "Reset all bindings", "Restablecer botones",
     "Réinitialiser les touches", "Belegung zurücksetzen", "Reimposta tutti i comandi",
     "Redefinir todos os comandos"},
    {"row.console_mode", "Console mode", "Modo de consola",
     "Mode console", "Konsolenmodus", "Modalità console", "Modo console"},
    {"row.text_language", "Text language", "Idioma del texto",
     "Langue du texte", "Textsprache", "Lingua dei testi", "Idioma do texto"},
    {"row.ui_language", "Interface language", "Idioma de la interfaz",
     "Langue de l'interface", "Sprache der Oberfläche", "Lingua dell'interfaccia", "Idioma da interface"},
    {"row.run_background", "Run in background", "Jugar en segundo plano",
     "Exécuter en arrière-plan", "Im Hintergrund laufen", "Esegui in background", "Executar em segundo plano"},
    {"row.pad_background", "Gamepad in background", "Mando en segundo plano",
     "Manette en arrière-plan", "Gamepad im Hintergrund", "Controller in background",
     "Controle em segundo plano"},
    {"row.fps_overlay", "FPS overlay", "Mostrar FPS",
     "Superposition FPS", "FPS-Overlay", "Overlay FPS", "Sobreposição de FPS"},
    {"row.report_problem", "Report a problem", "Informar de un problema",
     "Signaler un problème", "Problem melden", "Segnala un problema", "Relatar um problema"},
    {"row.mod_loader", "Mod loader", "Cargador de mods",
     "Chargeur de mods", "Mod-Lader", "Caricatore di mod", "Carregador de mods"},

    // ---- choice labels and values
    {"choice.open", "Open", "Abrir",
     "Ouvrir", "Öffnen", "Apri", "Abrir"},
    {"choice.auto", "Auto", "Automático",
     "Auto", "Auto", "Auto", "Automático"},
    {"choice.on", "On", "Sí",
     "Oui", "Ein", "Sì", "Sim"},
    {"choice.off", "Off", "No",
     "Non", "Aus", "No", "Não"},
    {"choice.unlimited", "Unlimited", "Sin límite",
     "Illimité", "Unbegrenzt", "Illimitato", "Ilimitado"},
    {"choice.docked", "Docked", "Base",
     "Dockée", "Docked", "Dockata", "Dockado"},
    {"choice.handheld", "Handheld", "Portátil",
     "Portable", "Handheld", "Portatile", "Portátil"},
    {"choice.windowed", "Windowed", "Ventana",
     "Fenêtré", "Fenster", "Finestra", "Janela"},
    {"choice.borderless", "Borderless", "Sin bordes",
     "Sans bordure", "Randlos", "Senza bordi", "Sem bordas"},
    {"choice.fullscreen", "Fullscreen", "Pantalla completa",
     "Plein écran", "Vollbild", "Schermo intero", "Tela cheia"},
    {"choice.fast", "Fast", "Rápida",
     "Rapide", "Schnell", "Veloce", "Rápido"},
    {"choice.fit", "Fit", "Ajustar",
     "Ajuster", "Anpassen", "Adatta", "Ajustar"},
    {"choice.stretch", "Stretch", "Estirar",
     "Étirer", "Strecken", "Allunga", "Esticar"},
    {"choice.native", "Native", "Nativa",
     "Native", "Nativ", "Nativa", "Nativa"},
    {"choice.full", "Full", "Completa",
     "Complète", "Voll", "Completa", "Completa"},
    {"choice.muted", "Muted", "Silencio",
     "Muet", "Stumm", "Muto", "Mudo"},
    {"choice.normal", "Normal", "Normal",
     "Normal", "Normal", "Normal", "Normal"},
    {"choice.low", "Low", "Baja",
     "Basse", "Niedrig", "Bassa", "Baixa"},
    {"choice.balanced", "Balanced", "Equilibrado",
     "Équilibré", "Ausgewogen", "Bilanciato", "Equilibrado"},
    {"choice.high", "High", "Alto",
     "Élevée", "Hoch", "Alta", "Alta"},
    {"choice.ultra", "Ultra", "Ultra",
     "Ultra", "Ultra", "Ultra", "Ultra"},
    {"choice.custom", "Custom", "Personalizado",
     "Personnalisé", "Individuell", "Personalizzato", "Personalizado"},
    {"choice.game", "Game", "Juego",
     "Jeu", "Spiel", "Gioco", "Jogo"},
    {"choice.gamepad", "Gamepad", "Mando",
     "Manette", "Gamepad", "Controller", "Controle"},
    {"choice.keyboard", "Keyboard", "Teclado",
     "Clavier", "Tastatur", "Tastiera", "Teclado"},
    {"choice.generic", "Generic", "Genérico",
     "Générique", "Allgemein", "Generico", "Genérico"},
    {"choice.xbox", "Xbox", "Xbox",
     "Xbox", "Xbox", "Xbox", "Xbox"},
    {"choice.dualsense", "DualSense", "DualSense",
     "DualSense", "DualSense", "DualSense", "DualSense"},
    {"choice.switch", "Switch", "Switch",
     "Switch", "Switch", "Switch", "Switch"},
    {"choice.steamdeck", "Steam Deck", "Steam Deck",
     "Steam Deck", "Steam Deck", "Steam Deck", "Steam Deck"},
    {"choice.legiongo", "Legion Go", "Legion Go",
     "Legion Go", "Legion Go", "Legion Go", "Legion Go"},
    {"choice.strong", "Strong", "Fuerte",
     "Forte", "Stark", "Forte", "Forte"},
    {"choice.bilinear", "Bilinear (game)", "Bilineal (juego)",
     "Bilinéaire (jeu)", "Bilinear (Spiel)", "Bilineare (gioco)", "Bilinear (jogo)"},
    {"choice.sharp_off", "0 (off)", "0 (desactivado)",
     "0 (désactivé)", "0 (aus)", "0 (disattivato)", "0 (desativado)"},
    {"choice.english", "English", "Inglés",
     "Anglais", "Englisch", "Inglese", "Inglês"},
    {"choice.spanish", "Spanish", "Español",
     "Espagnol", "Spanisch", "Spagnolo", "Espanhol"},
    {"choice.lang_en_us", "English (US)", "Inglés (EE. UU.)",
     "Anglais (US)", "Englisch (US)", "Inglese (US)", "Inglês (EUA)"},
    {"choice.lang_en_gb", "English (UK)", "Inglés (Reino Unido)",
     "Anglais (R.-U.)", "Englisch (UK)", "Inglese (UK)", "Inglês (RU)"},
    {"choice.lang_ja", "Japanese", "Japonés",
     "Japonais", "Japanisch", "Giapponese", "Japonês"},
    {"choice.lang_fr", "French", "Francés",
     "Français", "Französisch", "Francese", "Francês"},
    {"choice.lang_fr_ca", "French (Canada)", "Francés (Canadá)",
     "Français (Canada)", "Französisch (Kanada)", "Francese (Canada)", "Francês (Canadá)"},
    {"choice.lang_de", "German", "Alemán",
     "Allemand", "Deutsch", "Tedesco", "Alemão"},
    {"choice.lang_es_419", "Spanish (Latin America)", "Español (Latinoamérica)",
     "Espagnol (Amérique latine)", "Spanisch (Lateinamerika)", "Spagnolo (America Latina)",
     "Espanhol (América Latina)"},
    {"choice.lang_it", "Italian", "Italiano",
     "Italien", "Italienisch", "Italiano", "Italiano"},
    {"choice.lang_nl", "Dutch", "Neerlandés",
     "Néerlandais", "Niederländisch", "Olandese", "Holandês"},
    {"choice.lang_ru", "Russian", "Ruso",
     "Russe", "Russisch", "Russo", "Russo"},
    {"choice.lang_ko", "Korean", "Coreano",
     "Coréen", "Koreanisch", "Coreano", "Coreano"},
    {"choice.lang_zh_hans", "Chinese (simplified)", "Chino (simplificado)",
     "Chinois (simplifié)", "Chinesisch (vereinfacht)", "Cinese (semplificato)", "Chinês (simplificado)"},
    {"choice.lang_zh_hant", "Chinese (traditional)", "Chino (tradicional)",
     "Chinois (traditionnel)", "Chinesisch (traditionell)", "Cinese (tradizionale)", "Chinês (tradicional)"},
    {"choice.portuguese_br", "Portuguese (BR)", "Portugués (BR)",
     "Portugais (BR)", "Portugiesisch (BR)", "Portoghese (BR)", "Português (BR)"},

    // ---- action labels (matched by their title-cased English text from input.c)
    {"action.lstick_click", "L Stick Click", "Clic palanca izq.",
     "Clic stick G", "L-Stick-Klick", "Clic stick S", "Clique analógico esq."},
    {"action.rstick_click", "R Stick Click", "Clic palanca der.",
     "Clic stick D", "R-Stick-Klick", "Clic stick D", "Clique analógico dir."},
    {"action.dpad_up", "D-Pad Up", "Cruceta arriba",
     "Croix haut", "Steuerkreuz oben", "Croce su", "Direcional cima"},
    {"action.dpad_down", "D-Pad Down", "Cruceta abajo",
     "Croix bas", "Steuerkreuz unten", "Croce giù", "Direcional baixo"},
    {"action.dpad_left", "D-Pad Left", "Cruceta izquierda",
     "Croix gauche", "Steuerkreuz links", "Croce sinistra", "Direcional esquerda"},
    {"action.dpad_right", "D-Pad Right", "Cruceta derecha",
     "Croix droite", "Steuerkreuz rechts", "Croce destra", "Direcional direita"},
    {"action.lstick_up", "L Stick Up", "Palanca izq. arriba",
     "Stick G haut", "L-Stick oben", "Stick S su", "Analógico esq. cima"},
    {"action.lstick_down", "L Stick Down", "Palanca izq. abajo",
     "Stick G bas", "L-Stick unten", "Stick S giù", "Analógico esq. baixo"},
    {"action.lstick_left", "L Stick Left", "Palanca izq. izquierda",
     "Stick G gauche", "L-Stick links", "Stick S sinistra", "Analógico esq. esquerda"},
    {"action.lstick_right", "L Stick Right", "Palanca izq. derecha",
     "Stick G droite", "L-Stick rechts", "Stick S destra", "Analógico esq. direita"},
    {"action.rstick_up", "R Stick Up", "Palanca der. arriba",
     "Stick D haut", "R-Stick oben", "Stick D su", "Analógico dir. cima"},
    {"action.rstick_down", "R Stick Down", "Palanca der. abajo",
     "Stick D bas", "R-Stick unten", "Stick D giù", "Analógico dir. baixo"},
    {"action.rstick_left", "R Stick Left", "Palanca der. izquierda",
     "Stick D gauche", "R-Stick links", "Stick D sinistra", "Analógico dir. esquerda"},
    {"action.rstick_right", "R Stick Right", "Palanca der. derecha",
     "Stick D droite", "R-Stick rechts", "Stick D destra", "Analógico dir. direita"},

    // ---- help texts (keyed by help.<CRAFTED_ key without prefix>)
    {"help.WINDOW_MODE",
     "Borderless: a window over the whole monitor. Fullscreen: the monitor is the game's alone, at the window size. "
     "F11 switches too. You confirm the new mode within 15 seconds. Takes effect on Apply.",
     "Sin bordes: una ventana sobre todo el monitor. Pantalla completa: el monitor es solo del juego, al tamaño de la "
     "ventana. F11 también cambia de modo. Confirmas el modo nuevo en 15 segundos. Se aplica con Aplicar.",
     "Sans bordure : une fenêtre sur tout le moniteur. Plein écran : le moniteur est réservé au jeu, à la taille de la "
     "fenêtre. F11 change aussi de mode. Vous confirmez le nouveau mode dans les 15 secondes. S'applique avec "
     "Appliquer.",
     "Randlos: ein Fenster über den ganzen Monitor. Vollbild: Der Monitor gehört nur dem Spiel, in der Fenstergröße. "
     "F11 wechselt ebenfalls. Du bestätigst den neuen Modus innerhalb von 15 Sekunden. Gilt ab Übernehmen.",
     "Senza bordi: una finestra su tutto il monitor. Schermo intero: il monitor è solo del gioco, alla dimensione "
     "della finestra. Anche F11 cambia modalità. Confermi la nuova modalità entro 15 secondi. Si applica con Applica.",
     "Sem bordas: uma janela sobre todo o monitor. Tela cheia: o monitor fica só com o jogo, no tamanho da janela. "
     "F11 também alterna. Você confirma o novo modo em até 15 segundos. Aplica com Aplicar."},
    {"help.WINDOW_SIZE",
     "Windowed uses this size. Fullscreen picks the nearest supported mode. Borderless uses the desktop. You confirm the "
     "new size within 15 seconds. Takes effect on Apply.",
     "Ventana usa este tamaño. Pantalla completa elige el modo compatible más cercano. Sin bordes usa el escritorio. "
     "Confirmas el tamaño nuevo en 15 segundos. Se aplica con Aplicar.",
     "Fenêtré utilise cette taille. Plein écran choisit le mode compatible le plus proche. Sans bordure utilise le "
     "bureau. Vous confirmez la nouvelle taille dans les 15 secondes. S'applique avec Appliquer.",
     "Fenster nutzt diese Größe. Vollbild wählt den nächstgelegenen unterstützten Modus. Randlos nutzt den Desktop. Du "
     "bestätigst die neue Größe innerhalb von 15 Sekunden. Gilt ab Übernehmen.",
     "Finestra usa questa dimensione. Schermo intero sceglie la modalità supportata più vicina. Senza bordi usa il "
     "desktop. Confermi la nuova dimensione entro 15 secondi. Si applica con Applica.",
     "Janela usa este tamanho. Tela cheia escolhe o modo compatível mais próximo. Sem bordas usa a área de trabalho. "
     "Você confirma o novo tamanho em até 15 segundos. Aplica com Aplicar."},
    {"help.ASPECT",
     "Fit: the picture keeps its shape, with black bars in a window of another shape. Stretch: it fills the window. "
     "Takes effect on Apply.",
     "Ajustar: la imagen conserva su forma, con barras negras en una ventana de otra forma. Estirar: llena la ventana. "
     "Se aplica con Aplicar.",
     "Ajuster : l'image garde sa forme, avec des bandes noires dans une fenêtre d'une autre forme. Étirer : elle "
     "remplit la fenêtre. S'applique avec Appliquer.",
     "Anpassen: Das Bild behält seine Form, mit schwarzen Balken in einem anders geformten Fenster. Strecken: Es füllt "
     "das Fenster. Gilt ab Übernehmen.",
     "Adatta: l'immagine mantiene la sua forma, con bande nere in una finestra di forma diversa. Allunga: riempie la "
     "finestra. Si applica con Applica.",
     "Ajustar: a imagem mantém a forma, com faixas pretas em uma janela de outra forma. Esticar: preenche a janela. "
     "Aplica com Aplicar."},
    {"help.GAME_ASPECT",
     "The shape of the 3D view and the interface. Auto follows the window's shape. Wider shapes show more at the sides; "
     "16:10 keeps the height and trims the sides. Applies the next time you start the game.",
     "La forma de la vista 3D y de la interfaz. Automático sigue la forma de la ventana. Los formatos más anchos "
     "muestran más a los lados; 16:10 conserva la altura y recorta los lados. Se aplica la próxima vez que inicies el "
     "juego.",
     "La forme de la vue 3D et de l'interface. Auto suit la forme de la fenêtre. Les formats plus larges montrent plus "
     "sur les côtés ; le 16:10 garde la hauteur et coupe les côtés. S'applique au prochain démarrage du jeu.",
     "Die Form der 3D-Ansicht und der Oberfläche. Auto folgt der Fensterform. Breitere Formate zeigen mehr an den "
     "Seiten; 16:10 behält die Höhe und schneidet die Seiten ab. Gilt beim nächsten Spielstart.",
     "La forma della vista 3D e dell'interfaccia. Auto segue la forma della finestra. Formati più larghi mostrano di "
     "più ai lati; 16:10 mantiene l'altezza e taglia i lati. Si applica al prossimo avvio del gioco.",
     "O formato da visão 3D e da interface. Automático segue o formato da janela. Formatos mais largos mostram mais "
     "nas laterais; 16:10 mantém a altura e corta as laterais. Aplica na próxima vez que iniciar o jogo."},
    {"help.FPS_LIMIT",
     "Display follows the monitor's refresh rate up to 240 FPS. Unlimited removes the cap. Other caps can be typed into "
     "settings.ini or the launcher. Above 60 FPS is experimental and can cause glitches. Takes effect on Apply.",
     "Pantalla sigue la frecuencia del monitor hasta 240 FPS. Sin límite quita el tope. Otros límites se pueden "
     "escribir en settings.ini o en el lanzador. Por encima de 60 FPS es experimental y puede causar fallos. Se aplica "
     "con Aplicar.",
     "Affichage suit la fréquence du moniteur jusqu'à 240 FPS. Illimité supprime le plafond. D'autres limites se "
     "saisissent dans settings.ini ou le lanceur. Au-delà de 60 FPS, c'est expérimental et peut causer des glitches. "
     "S'applique avec Appliquer.",
     "Anzeige folgt der Monitorwiederholrate bis 240 FPS. Unbegrenzt hebt die Grenze auf. Andere Grenzen lassen sich in "
     "settings.ini oder im Launcher eintragen. Über 60 FPS ist experimentell und kann Fehler verursachen. Gilt ab "
     "Übernehmen.",
     "Schermo segue la frequenza del monitor fino a 240 FPS. Illimitato rimuove il limite. Altri limiti si possono "
     "scrivere in settings.ini o nel launcher. Oltre 60 FPS è sperimentale e può causare problemi. Si applica con "
     "Applica.",
     "Exibição segue a taxa de atualização do monitor até 240 FPS. Ilimitado remove o limite. Outros limites podem ser "
     "digitados em settings.ini ou no launcher. Acima de 60 FPS é experimental e pode causar falhas. Aplica com "
     "Aplicar."},
    {"help.VK_PRESENT",
     "Fast: no tearing or waiting, extra frames dropped. On: waits for the monitor. Off: no waiting, may tear. Takes "
     "effect on Apply.",
     "Rápida: sin desgarros ni espera, descarta cuadros sobrantes. Sí: espera al monitor. No: no espera y puede "
     "desgarrar la imagen. Se aplica con Aplicar.",
     "Rapide : sans déchirure ni attente, les images en trop sont ignorées. Oui : attend le moniteur. Non : sans "
     "attente, peut déchirer l'image. S'applique avec Appliquer.",
     "Schnell: kein Tearing oder Warten, überzählige Bilder werden verworfen. Ein: wartet auf den Monitor. Aus: kein "
     "Warten, kann reißen. Gilt ab Übernehmen.",
     "Veloce: senza tearing né attesa, i fotogrammi in eccesso vengono scartati. Sì: attende il monitor. No: nessuna "
     "attesa, può causare tearing. Si applica con Applica.",
     "Rápido: sem tearing nem espera, quadros extras são descartados. Sim: espera o monitor. Não: sem espera, pode "
     "rasgar a imagem. Aplica com Aplicar."},
    {"help.CAMERA_WIDTH",
     "Widens or narrows the camera's horizontal view. 100% matches the 16:9 view; higher values show more at the sides "
     "and lower values less. Takes effect on Apply.",
     "Amplía o reduce el campo horizontal de la cámara. 100% coincide con la vista 16:9; los valores más altos muestran "
     "más a los lados y los más bajos, menos. Se aplica con Aplicar.",
     "Élargit ou rétrécit le champ horizontal de la caméra. 100% correspond à la vue 16:9 ; les valeurs plus hautes "
     "montrent plus sur les côtés et les plus basses moins. S'applique avec Appliquer.",
     "Erweitert oder verengt das horizontale Sichtfeld der Kamera. 100% entspricht der 16:9-Ansicht; höhere Werte "
     "zeigen mehr an den Seiten, niedrigere weniger. Gilt ab Übernehmen.",
     "Allarga o restringe il campo orizzontale della telecamera. 100% corrisponde alla vista 16:9; valori più alti "
     "mostrano di più ai lati, quelli più bassi meno. Si applica con Applica.",
     "Alarga ou estreita o campo horizontal da câmera. 100% corresponde à visão 16:9; valores mais altos mostram mais "
     "nas laterais e os mais baixos, menos. Aplica com Aplicar."},
    {"help.PRESET",
     "Sets the 3D render scale, upscaler, anti-aliasing, depth of field, shadows, bloom and dynamic resolution together. "
     "It shows Custom after you change one of those settings yourself. Takes effect on Apply.",
     "Ajusta a la vez la escala 3D, el reescalado, el antialiasing, la profundidad de campo, las sombras, el resplandor "
     "y la resolución dinámica. Pasa a Personalizado si cambias uno de esos ajustes. Se aplica con Aplicar.",
     "Règle ensemble l'échelle de rendu 3D, la mise à l'échelle, l'anticrénelage, la profondeur de champ, les ombres, "
     "le halo et la résolution dynamique. Il affiche Personnalisé si vous modifiez l'un de ces réglages. S'applique "
     "avec Appliquer.",
     "Setzt 3D-Renderskala, Hochskalierung, Anti-Aliasing, Tiefenschärfe, Schatten, Bloom und dynamische Auflösung "
     "gemeinsam. Es zeigt Individuell, sobald du eine dieser Einstellungen selbst änderst. Gilt ab Übernehmen.",
     "Imposta insieme scala rendering 3D, upscaler, antialiasing, profondità di campo, ombre, bloom e risoluzione "
     "dinamica. Mostra Personalizzato se modifichi una di queste impostazioni. Si applica con Applica.",
     "Define juntos escala de renderização 3D, upscaler, anti-aliasing, profundidade de campo, sombras, bloom e "
     "resolução dinâmica. Mostra Personalizado se você alterar uma dessas opções. Aplica com Aplicar."},
    {"help.UPSCALER",
     "FSR 1 sharpens. Bilinear is softer. FSR 3.1 and DLSS are experimental and may leave trails. DLSS needs an RTX GPU "
     "and NVIDIA's DLSS library. If either fails, FSR 1 takes over. Takes effect on Apply.",
     "FSR 1 aporta nitidez. Bilineal es más suave. FSR 3.1 y DLSS son experimentales y pueden dejar estelas. DLSS "
     "necesita una GPU RTX y la biblioteca DLSS de NVIDIA. Si alguno falla, FSR 1 toma el relevo. Se aplica con "
     "Aplicar.",
     "FSR 1 accentue la netteté. Bilinéaire est plus doux. FSR 3.1 et DLSS sont expérimentaux et peuvent laisser des "
     "traînées. DLSS exige un GPU RTX et la bibliothèque DLSS de NVIDIA. Si l'un échoue, FSR 1 prend le relais. "
     "S'applique avec Appliquer.",
     "FSR 1 schärft. Bilinear ist weicher. FSR 3.1 und DLSS sind experimentell und können Schlieren hinterlassen. DLSS "
     "benötigt eine RTX-GPU und die DLSS-Bibliothek von NVIDIA. Wenn eines ausfällt, übernimmt FSR 1. Gilt ab "
     "Übernehmen.",
     "FSR 1 aumenta la nitidezza. Bilineare è più morbido. FSR 3.1 e DLSS sono sperimentali e possono lasciare scie. "
     "DLSS richiede una GPU RTX e la libreria DLSS di NVIDIA. Se uno dei due fallisce, subentra FSR 1. Si applica con "
     "Applica.",
     "FSR 1 aumenta a nitidez. Bilinear é mais suave. FSR 3.1 e DLSS são experimentais e podem deixar rastros. DLSS "
     "exige uma GPU RTX e a biblioteca DLSS da NVIDIA. Se um falhar, o FSR 1 assume. Aplica com Aplicar."},
    {"help.FSR_SHARPNESS",
     "How much FSR sharpens the upscaled 3D scene. 0 turns its sharpening pass off. Takes effect on Apply.",
     "Cuánto enfoca FSR la escena 3D reescalada. 0 desactiva su pase de enfoque. Se aplica con Aplicar.",
     "À quel point FSR accentue la scène 3D mise à l'échelle. 0 désactive sa passe de netteté. S'applique avec "
     "Appliquer.",
     "Wie stark FSR die hochskalierte 3D-Szene schärft. 0 schaltet den Schärfedurchgang aus. Gilt ab Übernehmen.",
     "Quanto FSR accentua la scena 3D ridimensionata. 0 disattiva il passaggio di nitidezza. Si applica con Applica.",
     "O quanto o FSR realça a cena 3D redimensionada. 0 desativa sua etapa de nitidez. Aplica com Aplicar."},
    {"help.SCENE_SCALE",
     "Experimental. Scales each side of the 3D scene against the game's own resolution, from 50% to 200%. Dynamic "
     "resolution uses this as its ceiling. The HUD keeps its resolution. Takes effect on Apply.",
     "Experimental. Escala cada lado de la escena 3D respecto a la resolución del propio juego, de 50% a 200%. La "
     "resolución dinámica usa este valor como límite máximo. El HUD conserva su resolución. Se aplica con Aplicar.",
     "Expérimental. Met à l'échelle chaque côté de la scène 3D par rapport à la résolution du jeu, de 50% à 200%. La "
     "résolution dynamique l'utilise comme plafond. Le HUD garde sa résolution. S'applique avec Appliquer.",
     "Experimentell. Skaliert jede Seite der 3D-Szene relativ zur eigenen Spielauflösung, von 50% bis 200%. Die "
     "dynamische Auflösung nutzt dies als Obergrenze. Das HUD behält seine Auflösung. Gilt ab Übernehmen.",
     "Sperimentale. Ridimensiona ogni lato della scena 3D rispetto alla risoluzione del gioco, dal 50% al 200%. La "
     "risoluzione dinamica lo usa come tetto. L'HUD mantiene la sua risoluzione. Si applica con Applica.",
     "Experimental. Redimensiona cada lado da cena 3D em relação à resolução do jogo, de 50% a 200%. A resolução "
     "dinâmica usa isso como teto. O HUD mantém sua resolução. Aplica com Aplicar."},
    {"help.DYNAMIC_RES",
     "Off keeps the internal 3D resolution fixed during gameplay and turns the engine's dynamic resolution off. On "
     "follows the Switch behavior. Takes effect on Apply.",
     "No mantiene fija la resolución interna 3D durante el juego y desactiva la resolución dinámica del motor. Sí "
     "sigue el comportamiento de Switch. Se aplica con Aplicar.",
     "Non garde la résolution 3D interne fixe pendant le jeu et désactive la résolution dynamique du moteur. Oui suit "
     "le comportement de la Switch. S'applique avec Appliquer.",
     "Aus hält die interne 3D-Auflösung im Spiel fest und schaltet die dynamische Auflösung der Engine ab. Ein folgt "
     "dem Switch-Verhalten. Gilt ab Übernehmen.",
     "No mantiene fissa la risoluzione 3D interna durante il gioco e disattiva la risoluzione dinamica del motore. Sì "
     "segue il comportamento di Switch. Si applica con Applica.",
     "Não mantém a resolução 3D interna fixa durante o jogo e desativa a resolução dinâmica do motor. Sim segue o "
     "comportamento do Switch. Aplica com Aplicar."},
    {"help.ANISO",
     "Keeps tiled textures sharper at an angle. Higher levels can cost GPU time. Game keeps the original filtering. "
     "Off disables the added filtering. Takes effect on Apply.",
     "Mantiene las texturas repetidas más nítidas en ángulo. Los niveles altos pueden costar tiempo de GPU. Juego "
     "conserva el filtrado original. No: desactiva el filtrado añadido. Se aplica con Aplicar.",
     "Garde les textures répétées plus nettes en angle. Les niveaux élevés peuvent coûter du temps GPU. Jeu conserve "
     "le filtrage d'origine. Non désactive le filtrage ajouté. S'applique avec Appliquer.",
     "Hält gekachelte Texturen im Winkel schärfer. Höhere Stufen kosten eventuell GPU-Zeit. Spiel behält die "
     "ursprüngliche Filterung. Aus deaktiviert die zusätzliche Filterung. Gilt ab Übernehmen.",
     "Mantiene le texture ripetute più nitide in angolazione. I livelli alti possono costare tempo GPU. Gioco mantiene "
     "il filtro originale. No disattiva il filtro aggiunto. Si applica con Applica.",
     "Mantém texturas repetidas mais nítidas em ângulo. Níveis altos podem custar tempo de GPU. Jogo mantém a "
     "filtragem original. Não desativa a filtragem adicionada. Aplica com Aplicar."},
    {"help.BRIGHTNESS",
     "Adjusts the final picture. 100% keeps the original brightness. Takes effect on Apply.",
     "Ajusta la imagen final. 100% conserva el brillo original. Se aplica con Aplicar.",
     "Ajuste l'image finale. 100% conserve la luminosité d'origine. S'applique avec Appliquer.",
     "Passt das Endbild an. 100% behält die ursprüngliche Helligkeit. Gilt ab Übernehmen.",
     "Regola l'immagine finale. 100% mantiene la luminosità originale. Si applica con Applica.",
     "Ajusta a imagem final. 100% mantém o brilho original. Aplica com Aplicar."},
    {"help.SATURATION",
     "Adjusts the colours' intensity. 0% is grey, 100% keeps the original colours. Takes effect on Apply.",
     "Ajusta la intensidad de los colores. 0% es gris, 100% conserva los colores originales. Se aplica con Aplicar.",
     "Ajuste l'intensité des couleurs. 0% est gris, 100% conserve les couleurs d'origine. S'applique avec Appliquer.",
     "Passt die Farbintensität an. 0% ist grau, 100% behält die Originalfarben. Gilt ab Übernehmen.",
     "Regola l'intensità dei colori. 0% è grigio, 100% mantiene i colori originali. Si applica con Applica.",
     "Ajusta a intensidade das cores. 0% é cinza, 100% mantém as cores originais. Aplica com Aplicar."},
    {"help.SHARPEN",
     "Sharpens the final picture. Off keeps the image unchanged. Higher values add a stronger edge boost. Takes "
     "effect on Apply.",
     "Aumenta la nitidez de la imagen final. No: mantiene la imagen tal cual. Los valores altos añaden un realce de "
     "bordes más fuerte. Se aplica con Aplicar.",
     "Accentue la netteté de l'image finale. Non garde l'image inchangée. Les valeurs élevées renforcent davantage les "
     "bords. S'applique avec Appliquer.",
     "Schärft das Endbild. Aus lässt das Bild unverändert. Höhere Werte verstärken die Kantenbetonung. Gilt ab "
     "Übernehmen.",
     "Aumenta la nitidezza dell'immagine finale. No lascia l'immagine invariata. Valori più alti rafforzano i "
     "contorni. Si applica con Applica.",
     "Aumenta a nitidez da imagem final. Não mantém a imagem inalterada. Valores mais altos reforçam mais as bordas. "
     "Aplica com Aplicar."},
    {"help.VIGNETTE",
     "Adds a soft darkening around the edges of the final picture. Off keeps the whole picture at full brightness. "
     "Takes effect on Apply.",
     "Añade un oscurecimiento suave alrededor de los bordes de la imagen final. No: mantiene toda la imagen a pleno "
     "brillo. Se aplica con Aplicar.",
     "Ajoute un assombrissement doux autour des bords de l'image finale. Non garde toute l'image à pleine luminosité. "
     "S'applique avec Appliquer.",
     "Fügt eine sanfte Abdunklung an den Rändern des Endbilds hinzu. Aus hält das ganze Bild auf voller Helligkeit. "
     "Gilt ab Übernehmen.",
     "Aggiunge un leggero oscuramento attorno ai bordi dell'immagine finale. No mantiene tutta l'immagine a piena "
     "luminosità. Si applica con Applica.",
     "Adiciona um leve escurecimento ao redor das bordas da imagem final. Não mantém toda a imagem no brilho máximo. "
     "Aplica com Aplicar."},
    {"help.DOF",
     "Off disables depth of field for a sharper image and better performance. Native keeps the Switch blur scale. "
     "Full scales depth-of-field blur with resolution. Takes effect on Apply.",
     "No: desactiva la profundidad de campo para una imagen más nítida y mejor rendimiento. Nativa mantiene la escala "
     "de desenfoque de Switch. Completa escala el desenfoque con la resolución. Se aplica con Aplicar.",
     "Non désactive la profondeur de champ pour une image plus nette et de meilleures performances. Native garde "
     "l'échelle de flou de la Switch. Complète adapte le flou à la résolution. S'applique avec Appliquer.",
     "Aus deaktiviert die Tiefenschärfe für ein schärferes Bild und bessere Leistung. Nativ behält den "
     "Switch-Unschärfemaßstab. Voll skaliert die Tiefenschärfe-Unschärfe mit der Auflösung. Gilt ab Übernehmen.",
     "No disattiva la profondità di campo per un'immagine più nitida e prestazioni migliori. Nativa mantiene la scala "
     "di sfocatura di Switch. Completa adatta la sfocatura alla risoluzione. Si applica con Applica.",
     "Não desativa a profundidade de campo para uma imagem mais nítida e melhor desempenho. Nativa mantém a escala de "
     "desfoque do Switch. Completa ajusta o desfoque à resolução. Aplica com Aplicar."},
    {"help.AA",
     "SMAA 1x smooths edges with a small cost. FXAA is cheaper and softer. Off disables anti-aliasing. Takes effect on "
     "Apply.",
     "SMAA 1x suaviza los bordes con un coste pequeño. FXAA es más económico y suave. No desactiva el antialiasing. Se "
     "aplica con Aplicar.",
     "SMAA 1x lisse les bords à faible coût. FXAA est plus léger et plus doux. Non désactive l'anticrénelage. "
     "S'applique avec Appliquer.",
     "SMAA 1x glättet Kanten mit geringen Kosten. FXAA ist günstiger und weicher. Aus deaktiviert Anti-Aliasing. Gilt "
     "ab Übernehmen.",
     "SMAA 1x leviga i bordi con un costo ridotto. FXAA è più economico e morbido. No disattiva l'antialiasing. Si "
     "applica con Applica.",
     "SMAA 1x suaviza as bordas com baixo custo. FXAA é mais barato e suave. Não desativa o anti-aliasing. Aplica com "
     "Aplicar."},
    {"help.SHADOWS",
     "Turns the scene's dynamic shadows on or off. Takes effect on Apply.",
     "Activa o desactiva las sombras dinámicas de la escena. Se aplica con Aplicar.",
     "Active ou désactive les ombres dynamiques de la scène. S'applique avec Appliquer.",
     "Schaltet die dynamischen Schatten der Szene ein oder aus. Gilt ab Übernehmen.",
     "Attiva o disattiva le ombre dinamiche della scena. Si applica con Applica.",
     "Ativa ou desativa as sombras dinâmicas da cena. Aplica com Aplicar."},
    {"help.BLOOM",
     "Adds a soft glow around bright lights and highlights. Takes effect on Apply.",
     "Añade un resplandor suave alrededor de luces y brillos. Se aplica con Aplicar.",
     "Ajoute une lueur douce autour des lumières vives et des reflets. S'applique avec Appliquer.",
     "Fügt einen sanften Schein um helle Lichter und Glanzlichter hinzu. Gilt ab Übernehmen.",
     "Aggiunge un bagliore morbido attorno a luci intense e punti luminosi. Si applica con Applica.",
     "Adiciona um brilho suave ao redor de luzes fortes e realces. Aplica com Aplicar."},
    {"help.VOLUME",
     "Adjusts all game audio. Muted is silence. Your system volume stays the same. Takes effect on Apply.",
     "Ajusta todo el audio del juego. Silencio no deja oír nada. El volumen del sistema no cambia. Se aplica con "
     "Aplicar.",
     "Ajuste tout l'audio du jeu. Muet coupe le son. Le volume du système ne change pas. S'applique avec Appliquer.",
     "Passt den gesamten Spielton an. Stumm bedeutet Stille. Die Systemlautstärke bleibt gleich. Gilt ab Übernehmen.",
     "Regola tutto l'audio del gioco. Muto è silenzio. Il volume di sistema resta invariato. Si applica con Applica.",
     "Ajusta todo o áudio do jogo. Mudo é silêncio. O volume do sistema não muda. Aplica com Aplicar."},
    {"help.GAME_VOLUME",
     "Overall gameplay level after Music, Voices and Effects. Master volume also applies. Takes effect on Apply.",
     "Nivel general del juego después de Música, Voces y Efectos. El volumen general también cuenta. Se aplica con "
     "Aplicar.",
     "Niveau général du jeu après Musique, Voix et Effets. Le volume général s'applique aussi. S'applique avec "
     "Appliquer.",
     "Gesamtpegel des Spiels nach Musik, Stimmen und Effekten. Die Gesamtlautstärke gilt ebenfalls. Gilt ab Übernehmen.",
     "Livello generale del gioco dopo Musica, Voci ed Effetti. Si applica anche il volume generale. Si applica con "
     "Applica.",
     "Nível geral do jogo após Música, Vozes e Efeitos. O volume geral também se aplica. Aplica com Aplicar."},
    {"help.MUSIC_VOLUME",
     "Music routed through the game's music bus. Movie soundtracks follow Movie mix. Takes effect on Apply.",
     "Música que pasa por el bus de música del juego. Las bandas sonoras de los videos siguen Audio de videos. Se "
     "aplica con Aplicar.",
     "Musique passant par le bus musique du jeu. Les bandes-son des vidéos suivent Mixage des vidéos. S'applique avec "
     "Appliquer.",
     "Musik über den Musik-Bus des Spiels. Film-Soundtracks folgen Film-Mix. Gilt ab Übernehmen.",
     "Musica instradata sul bus musicale del gioco. Le colonne sonore dei video seguono Mix dei video. Si applica con "
     "Applica.",
     "Música roteada pelo barramento de música do jogo. Trilhas de vídeos seguem Mixagem de vídeos. Aplica com "
     "Aplicar."},
    {"help.VOICE_VOLUME",
     "Character dialogue. Creature calls and sounds mixed with actions follow Effects. Takes effect on Apply.",
     "Diálogos de los personajes. Los sonidos y llamadas de criaturas mezclados con acciones siguen Efectos. Se aplica "
     "con Aplicar.",
     "Dialogues des personnages. Les cris et sons de créatures mêlés aux actions suivent Effets. S'applique avec "
     "Appliquer.",
     "Dialoge der Figuren. Rufe und Geräusche von Kreaturen, die mit Aktionen gemischt sind, folgen Effekte. Gilt ab "
     "Übernehmen.",
     "Dialoghi dei personaggi. Versi e suoni delle creature mixati con le azioni seguono Effetti. Si applica con "
     "Applica.",
     "Diálogos dos personagens. Sons e chamados de criaturas misturados às ações seguem Efeitos. Aplica com Aplicar."},
    {"help.EFFECTS_VOLUME",
     "Actions, surroundings, creature calls and interface sounds. Takes effect on Apply.",
     "Acciones, entorno, llamadas de criaturas y sonidos de la interfaz. Se aplica con Aplicar.",
     "Actions, environnement, cris de créatures et sons de l'interface. S'applique avec Appliquer.",
     "Aktionen, Umgebung, Rufe von Kreaturen und Oberflächentöne. Gilt ab Übernehmen.",
     "Azioni, ambiente, versi delle creature e suoni dell'interfaccia. Si applica con Applica.",
     "Ações, ambiente, chamados de criaturas e sons da interface. Aplica com Aplicar."},
    {"help.MOVIE_VOLUME",
     "The separate audio stream of movies. Sounds the game plays over a movie keep their game mix level. Takes effect "
     "on Apply.",
     "El audio separado de los videos. Los sonidos que el juego reproduce sobre un video mantienen el nivel de Audio "
     "del juego. Se aplica con Aplicar.",
     "Le flux audio séparé des vidéos. Les sons que le jeu joue par-dessus une vidéo gardent le niveau de Mixage du "
     "jeu. S'applique avec Appliquer.",
     "Der separate Audiostream von Filmen. Töne, die das Spiel über einem Film abspielt, behalten den Pegel des "
     "Spiel-Mix. Gilt ab Übernehmen.",
     "Il flusso audio separato dei video. I suoni che il gioco riproduce sopra un video mantengono il livello di Mix "
     "del gioco. Si applica con Applica.",
     "O fluxo de áudio separado dos vídeos. Sons que o jogo reproduz sobre um vídeo mantêm o nível de Mixagem do jogo. "
     "Aplica com Aplicar."},
    {"help.BACKGROUND_MUTE",
     "Silences the game while another window has the focus. Returning restores your volume. Takes effect on Apply.",
     "Silencia el juego mientras otra ventana tiene el foco. Al volver se restaura el volumen. Se aplica con Aplicar.",
     "Coupe le son du jeu quand une autre fenêtre a le focus. Le retour restaure votre volume. S'applique avec "
     "Appliquer.",
     "Schaltet das Spiel stumm, während ein anderes Fenster den Fokus hat. Beim Zurückkehren wird die Lautstärke "
     "wiederhergestellt. Gilt ab Übernehmen.",
     "Silenzia il gioco mentre un'altra finestra ha il focus. Tornando ripristina il volume. Si applica con Applica.",
     "Silencia o jogo enquanto outra janela tem o foco. Ao voltar, seu volume é restaurado. Aplica com Aplicar."},
    {"help.OUTPUT_DEVICE",
     "Auto follows your system's output. A numbered device is used if it is there, else Auto. Applies the next time you "
     "start the game.",
     "Automático sigue la salida del sistema. Un dispositivo numerado se usa si está disponible; si no, Automático. Se "
     "aplica la próxima vez que inicies el juego.",
     "Auto suit la sortie du système. Un périphérique numéroté est utilisé s'il est présent, sinon Auto. S'applique au "
     "prochain démarrage du jeu.",
     "Auto folgt der Systemausgabe. Ein nummeriertes Gerät wird genutzt, wenn es vorhanden ist, sonst Auto. Gilt beim "
     "nächsten Spielstart.",
     "Auto segue l'uscita del sistema. Un dispositivo numerato viene usato se presente, altrimenti Auto. Si applica al "
     "prossimo avvio del gioco.",
     "Automático segue a saída do sistema. Um dispositivo numerado é usado se existir; caso contrário, Automático. "
     "Aplica na próxima vez que iniciar o jogo."},
    {"help.ACTION_MAP_CONTROLS",
     "Choose a Switch button or stick direction, then assign your own keys or gamepad buttons.",
     "Elige un botón o una dirección de palanca de Switch y asígnale tus teclas o botones del mando.",
     "Choisissez un bouton Switch ou une direction de stick, puis assignez vos propres touches ou boutons de manette.",
     "Wähle eine Switch-Taste oder Stickrichtung und weise dann eigene Tasten oder Gamepad-Tasten zu.",
     "Scegli un pulsante Switch o una direzione dello stick, poi assegna i tuoi tasti o pulsanti del controller.",
     "Escolha um botão do Switch ou uma direção do analógico e atribua suas próprias teclas ou botões do controle."},
    {"help.CONTROLLER",
     "Auto keeps the current gamepad. A numbered slot switches to that connected gamepad, or another one if it is "
     "missing. Takes effect on Apply.",
     "Automático mantiene el mando actual. Una ranura numerada cambia a ese mando conectado, u otro si no está. Se "
     "aplica con Aplicar.",
     "Auto garde la manette actuelle. Un emplacement numéroté bascule vers cette manette connectée, ou une autre si "
     "elle manque. S'applique avec Appliquer.",
     "Auto behält das aktuelle Gamepad. Ein nummerierter Platz wechselt zu diesem verbundenen Gamepad oder einem "
     "anderen, wenn es fehlt. Gilt ab Übernehmen.",
     "Auto mantiene il controller attuale. Uno slot numerato passa a quel controller collegato, o a un altro se manca. "
     "Si applica con Applica.",
     "Automático mantém o controle atual. Um slot numerado muda para aquele controle conectado, ou outro se ele "
     "faltar. Aplica com Aplicar."},
    {"help.P2_INPUT",
     "Chooses how Player 2 is controlled. Auto uses a second gamepad when one is connected, or the keyboard otherwise. "
     "Gamepad uses only a second gamepad. Keyboard uses the keyboard. Off turns Player 2 input off. Takes effect on "
     "Apply.",
     "Elige cómo se controla el jugador 2. Automático usa un segundo mando si hay uno conectado o el teclado en caso "
     "contrario. Mando usa solo un segundo mando. Teclado usa el teclado. No desactiva la entrada del jugador 2. Se "
     "aplica con Aplicar.",
     "Choisit comment le joueur 2 est contrôlé. Auto utilise une deuxième manette si elle est connectée, sinon le "
     "clavier. Manette utilise uniquement une deuxième manette. Clavier utilise le clavier. Non désactive l'entrée du "
     "joueur 2. S'applique avec Appliquer.",
     "Wählt, wie Spieler 2 gesteuert wird. Auto nutzt ein zweites Gamepad, wenn eines verbunden ist, sonst die "
     "Tastatur. Gamepad nutzt nur ein zweites Gamepad. Tastatur nutzt die Tastatur. Aus schaltet die Eingabe von "
     "Spieler 2 ab. Gilt ab Übernehmen.",
     "Sceglie come controllare il giocatore 2. Auto usa un secondo controller se collegato, altrimenti la tastiera. "
     "Controller usa solo un secondo controller. Tastiera usa la tastiera. No disattiva l'input del giocatore 2. Si "
     "applica con Applica.",
     "Escolhe como o jogador 2 é controlado. Automático usa um segundo controle se houver um conectado ou o teclado "
     "caso contrário. Controle usa apenas um segundo controle. Teclado usa o teclado. Não desativa a entrada do "
     "jogador 2. Aplica com Aplicar."},
    {"help.RUMBLE",
     "How strongly the gamepad rumbles when the game vibrates the controller. Off: never. Takes effect on Apply.",
     "Con cuánta fuerza vibra el mando cuando el juego lo hace vibrar. No: nunca. Se aplica con Aplicar.",
     "Force des vibrations de la manette quand le jeu la fait vibrer. Non : jamais. S'applique avec Appliquer.",
     "Wie stark das Gamepad vibriert, wenn das Spiel den Controller vibrieren lässt. Aus: nie. Gilt ab Übernehmen.",
     "Quanto forte vibra il controller quando il gioco lo fa vibrare. No: mai. Si applica con Applica.",
     "Com que força o controle vibra quando o jogo aciona a vibração. Não: nunca. Aplica com Aplicar."},
    {"help.HD_RUMBLE",
     "Uses DualSense HD rumble over USB or Bluetooth when available, falling back to standard controller vibration. "
     "Takes effect on Apply.",
     "Usa la vibración HD de DualSense por USB o Bluetooth cuando está disponible y, si no, la vibración estándar del "
     "mando. Se aplica con Aplicar.",
     "Utilise la vibration HD du DualSense en USB ou Bluetooth si disponible, sinon la vibration standard du "
     "contrôleur. S'applique avec Appliquer.",
     "Nutzt DualSense-HD-Rumble über USB oder Bluetooth, wenn verfügbar, sonst die Standard-Controllervibration. Gilt "
     "ab Übernehmen.",
     "Usa la vibrazione HD del DualSense via USB o Bluetooth quando disponibile, altrimenti la vibrazione standard del "
     "controller. Si applica con Applica.",
     "Usa a vibração HD do DualSense via USB ou Bluetooth quando disponível; se não, a vibração padrão do controle. "
     "Aplica com Aplicar."},
    {"help.LEFT_DEADZONE",
     "Raise this if your character moves when you let go of the stick. Lower values answer smaller movements. Takes "
     "effect on Apply.",
     "Sube este valor si el personaje se mueve al soltar la palanca. Los valores bajos responden a movimientos más "
     "pequeños. Se aplica con Aplicar.",
     "Augmentez cette valeur si le personnage bouge quand vous relâchez le stick. Des valeurs plus basses répondent à "
     "des mouvements plus petits. S'applique avec Appliquer.",
     "Erhöhe diesen Wert, wenn sich die Figur beim Loslassen des Sticks bewegt. Niedrigere Werte reagieren auf "
     "kleinere Bewegungen. Gilt ab Übernehmen.",
     "Alza questo valore se il personaggio si muove quando rilasci lo stick. Valori più bassi rispondono a movimenti "
     "più piccoli. Si applica con Applica.",
     "Aumente este valor se o personagem se move ao soltar o analógico. Valores mais baixos respondem a movimentos "
     "menores. Aplica com Aplicar."},
    {"help.RIGHT_DEADZONE",
     "Raise this if the camera drifts when you let go of the stick. Takes effect on Apply.",
     "Sube este valor si la cámara se mueve al soltar la palanca. Se aplica con Aplicar.",
     "Augmentez cette valeur si la caméra dérive quand vous relâchez le stick. S'applique avec Appliquer.",
     "Erhöhe diesen Wert, wenn die Kamera beim Loslassen des Sticks wandert. Gilt ab Übernehmen.",
     "Alza questo valore se la telecamera scorre quando rilasci lo stick. Si applica con Applica.",
     "Aumente este valor se a câmera se move ao soltar o analógico. Aplica com Aplicar."},
    {"help.INVERT_RIGHT_X",
     "Reverses left and right for the right stick and its keyboard bindings, menus included. Takes effect on Apply.",
     "Invierte izquierda y derecha en la palanca derecha y sus teclas, incluidos los menús. Se aplica con Aplicar.",
     "Inverse gauche et droite pour le stick D et ses touches, menus compris. S'applique avec Appliquer.",
     "Kehrt links und rechts für den rechten Stick und seine Tastenzuweisungen um, Menüs inbegriffen. Gilt ab "
     "Übernehmen.",
     "Inverte sinistra e destra per lo stick D e i relativi tasti, menu inclusi. Si applica con Applica.",
     "Inverte esquerda e direita no analógico direito e em suas teclas, menus incluídos. Aplica com Aplicar."},
    {"help.INVERT_RIGHT_Y",
     "Reverses up and down for the right stick and its keyboard bindings, menus included. Takes effect on Apply.",
     "Invierte arriba y abajo en la palanca derecha y sus teclas, incluidos los menús. Se aplica con Aplicar.",
     "Inverse haut et bas pour le stick D et ses touches, menus compris. S'applique avec Appliquer.",
     "Kehrt oben und unten für den rechten Stick und seine Tastenzuweisungen um, Menüs inbegriffen. Gilt ab Übernehmen.",
     "Inverte su e giù per lo stick D e i relativi tasti, menu inclusi. Si applica con Applica.",
     "Inverte cima e baixo no analógico direito e em suas teclas, menus incluídos. Aplica com Aplicar."},
    {"help.STICK_SENSITIVITY",
     "Scales the physical right stick after its dead zone. Higher values reach full turning speed sooner. Takes effect "
     "on Apply.",
     "Escala la palanca derecha física después de su zona muerta. Los valores altos alcanzan la velocidad máxima de "
     "giro antes. Se aplica con Aplicar.",
     "Met à l'échelle le stick droit physique après sa zone morte. Des valeurs plus hautes atteignent plus vite la "
     "vitesse de rotation maximale. S'applique avec Appliquer.",
     "Skaliert den physischen rechten Stick nach seiner Totzone. Höhere Werte erreichen schneller die volle "
     "Drehgeschwindigkeit. Gilt ab Übernehmen.",
     "Ridimensiona lo stick destro fisico dopo la sua zona morta. Valori più alti raggiungono prima la velocità di "
     "rotazione massima. Si applica con Applica.",
     "Escala o analógico direito físico após sua zona morta. Valores mais altos atingem a velocidade máxima de giro "
     "mais rápido. Aplica com Aplicar."},
    {"help.MOUSE_CAMERA",
     "Hold the right mouse button and move the mouse to steer the right stick. The game limits the turning speed. "
     "Takes effect on Apply.",
     "Mantén pulsado el botón derecho del ratón y muévelo para manejar la palanca derecha. El juego limita la "
     "velocidad de giro. Se aplica con Aplicar.",
     "Maintenez le bouton droit de la souris et déplacez-la pour piloter le stick D. Le jeu limite la vitesse de "
     "rotation. S'applique avec Appliquer.",
     "Halte die rechte Maustaste gedrückt und bewege die Maus, um den rechten Stick zu steuern. Das Spiel begrenzt die "
     "Drehgeschwindigkeit. Gilt ab Übernehmen.",
     "Tieni premuto il tasto destro del mouse e muovilo per comandare lo stick D. Il gioco limita la velocità di "
     "rotazione. Si applica con Applica.",
     "Segure o botão direito do mouse e mova-o para controlar o analógico direito. O jogo limita a velocidade de giro. "
     "Aplica com Aplicar."},
    {"help.MOUSE_SENSITIVITY",
     "How much mouse movement turns the camera while the right mouse button is held. Takes effect on Apply.",
     "Cuánto gira la cámara al mover el ratón mientras mantienes pulsado el botón derecho. Se aplica con Aplicar.",
     "À quel point le mouvement de la souris fait tourner la caméra quand le bouton droit est maintenu. S'applique "
     "avec Appliquer.",
     "Wie stark die Mausbewegung die Kamera dreht, während die rechte Maustaste gehalten wird. Gilt ab Übernehmen.",
     "Quanto il movimento del mouse fa ruotare la telecamera mentre il tasto destro è premuto. Si applica con Applica.",
     "O quanto o movimento do mouse gira a câmera enquanto o botão direito está pressionado. Aplica com Aplicar."},
    {"help.GLYPHS",
     "Chooses the button icons shown on screen. Auto follows the connected controller; Switch keeps the original "
     "icons. Takes effect on Apply.",
     "Elige los iconos de los botones que se ven en pantalla. Automático sigue al mando conectado; Switch mantiene los "
     "iconos originales. Se aplica con Aplicar.",
     "Choisit les icônes de boutons affichées à l'écran. Auto suit la manette connectée ; Switch garde les icônes "
     "d'origine. S'applique avec Appliquer.",
     "Wählt die auf dem Bildschirm gezeigten Tastensymbole. Auto folgt dem verbundenen Controller; Switch behält die "
     "ursprünglichen Symbole. Gilt ab Übernehmen.",
     "Sceglie le icone dei pulsanti mostrate sullo schermo. Auto segue il controller collegato; Switch mantiene le "
     "icone originali. Si applica con Applica.",
     "Escolhe os ícones dos botões exibidos na tela. Automático segue o controle conectado; Switch mantém os ícones "
     "originais. Aplica com Aplicar."},
    {"help.OPERATION_MODE",
     "Whether the game runs as on a docked or a handheld console. Applies the next time you start the game.",
     "Si el juego funciona como en una consola de base o portátil. Se aplica la próxima vez que inicies el juego.",
     "Si le jeu fonctionne comme sur une console dockée ou portable. S'applique au prochain démarrage du jeu.",
     "Ob das Spiel wie auf einer gedockten oder Handheld-Konsole läuft. Gilt beim nächsten Spielstart.",
     "Se il gioco funziona come su una console dockata o portatile. Si applica al prossimo avvio del gioco.",
     "Se o jogo roda como em um console dockado ou portátil. Aplica na próxima vez que iniciar o jogo."},
    {"help.LANG",
     "The language of the game's text. Auto: your system's language, or English (US) when the game does not have it. "
     "Applies the next time you start the game.",
     "El idioma del texto del juego. Automático: el idioma del sistema, o Inglés (EE. UU.) si el juego no lo tiene. Se "
     "aplica la próxima vez que inicies el juego.",
     "La langue du texte du jeu. Auto : la langue de votre système, ou Anglais (US) si le jeu ne la propose pas. "
     "S'applique au prochain démarrage du jeu.",
     "Die Sprache des Spieltexts. Auto: die Systemsprache oder Englisch (US), wenn das Spiel sie nicht hat. Gilt beim "
     "nächsten Spielstart.",
     "La lingua dei testi del gioco. Auto: la lingua di sistema, o Inglese (US) se il gioco non la supporta. Si applica "
     "al prossimo avvio del gioco.",
     "O idioma do texto do jogo. Automático: o idioma do sistema, ou Inglês (EUA) quando o jogo não o tem. Aplica na "
     "próxima vez que iniciar o jogo."},
    {"help.UI_LANG",
     "The language of the CraftedRecomp menus and overlay. Auto uses Spanish when the system is in Spanish and English "
     "otherwise. Takes effect on Apply.",
     "El idioma de los menús y la superposición de CraftedRecomp. Automático usa español si el sistema está en español "
     "y inglés en caso contrario. Se aplica con Aplicar.",
     "La langue des menus et de la superposition CraftedRecomp. Auto utilise l'espagnol si le système est en espagnol, "
     "sinon l'anglais. S'applique avec Appliquer.",
     "Die Sprache der CraftedRecomp-Menüs und des Overlays. Auto nutzt Spanisch, wenn das System auf Spanisch steht, "
     "sonst Englisch. Gilt ab Übernehmen.",
     "La lingua dei menu e dell'overlay di CraftedRecomp. Auto usa lo spagnolo se il sistema è in spagnolo, altrimenti "
     "l'inglese. Si applica con Applica.",
     "O idioma dos menus e da sobreposição do CraftedRecomp. Automático usa espanhol se o sistema estiver em espanhol "
     "e inglês caso contrário. Aplica com Aplicar."},
    {"help.ASSUME_FOCUS",
     "On keeps the game running when you switch windows. Off pauses gameplay and loading until you return. Takes effect "
     "on Apply.",
     "Sí mantiene el juego en marcha al cambiar de ventana. No pausa el juego y la carga hasta que vuelves. Se aplica "
     "con Aplicar.",
     "Oui garde le jeu en marche quand vous changez de fenêtre. Non met en pause le jeu et le chargement jusqu'à votre "
     "retour. S'applique avec Appliquer.",
     "Ein lässt das Spiel weiterlaufen, wenn du das Fenster wechselst. Aus pausiert Spiel und Laden bis zu deiner "
     "Rückkehr. Gilt ab Übernehmen.",
     "Sì mantiene il gioco in esecuzione quando cambi finestra. No mette in pausa gioco e caricamento fino al ritorno. "
     "Si applica con Applica.",
     "Sim mantém o jogo rodando ao trocar de janela. Não pausa o jogo e o carregamento até você voltar. Aplica com "
     "Aplicar."},
    {"help.BACKGROUND_INPUT",
     "On: the gamepad keeps controlling the game while another window has the focus, with Run in background on. The "
     "keyboard works only in the game's window. Takes effect on Apply.",
     "Sí: el mando sigue controlando el juego mientras otra ventana tiene el foco, con Jugar en segundo plano "
     "activado. El teclado solo funciona en la ventana del juego. Se aplica con Aplicar.",
     "Oui : la manette continue de contrôler le jeu quand une autre fenêtre a le focus, avec Exécuter en arrière-plan "
     "activé. Le clavier ne marche que dans la fenêtre du jeu. S'applique avec Appliquer.",
     "Ein: Das Gamepad steuert das Spiel weiter, während ein anderes Fenster den Fokus hat, mit Im Hintergrund laufen "
     "an. Die Tastatur wirkt nur im Spielfenster. Gilt ab Übernehmen.",
     "Sì: il controller continua a controllare il gioco mentre un'altra finestra ha il focus, con Esegui in background "
     "attivo. La tastiera funziona solo nella finestra del gioco. Si applica con Applica.",
     "Sim: o controle continua controlando o jogo enquanto outra janela tem o foco, com Executar em segundo plano "
     "ativado. O teclado funciona só na janela do jogo. Aplica com Aplicar."},
    {"help.FPS_OVERLAY",
     "Shows the game's frame rate and frame time in the top left corner, averaged over half a second. Takes effect on "
     "Apply.",
     "Muestra los FPS y el tiempo de cada fotograma en la esquina superior izquierda, promediados durante medio "
     "segundo. Se aplica con Aplicar.",
     "Affiche les images par seconde et le temps par image du jeu en haut à gauche, moyennés sur une demi-seconde. "
     "S'applique avec Appliquer.",
     "Zeigt Bildrate und Bildzeit des Spiels oben links an, gemittelt über eine halbe Sekunde. Gilt ab Übernehmen.",
     "Mostra frame rate e tempo per fotogramma del gioco in alto a sinistra, mediati su mezzo secondo. Si applica con "
     "Applica.",
     "Mostra a taxa de quadros e o tempo por quadro do jogo no canto superior esquerdo, com média de meio segundo. "
     "Aplica com Aplicar."},
    {"help.ACTION_RESTORE_DEFAULTS",
     "Stages this group's default values. Map controls has its own reset. Takes effect on Apply.",
     "Prepara los valores por defecto de este grupo. Asignar botones tiene su propio restablecimiento. Se aplica con "
     "Aplicar.",
     "Prépare les valeurs par défaut de ce groupe. Assigner les touches a sa propre réinitialisation. S'applique avec "
     "Appliquer.",
     "Bereitet die Standardwerte dieser Gruppe vor. Tastenbelegung hat einen eigenen Zurücksetzen-Schritt. Gilt ab "
     "Übernehmen.",
     "Prepara i valori predefiniti di questo gruppo. Assegna comandi ha il proprio ripristino. Si applica con Applica.",
     "Prepara os valores padrão deste grupo. Mapear controles tem sua própria redefinição. Aplica com Aplicar."},
    {"help.ACTION_MAP_RESET",
     "Stages the default keyboard and gamepad bindings. Stick settings and rumble stay as they are. Takes effect on "
     "Apply.",
     "Prepara las asignaciones por defecto de teclado y mando. Los ajustes de las palancas y la vibración no cambian. "
     "Se aplica con Aplicar.",
     "Prépare les assignations par défaut du clavier et de la manette. Les réglages des sticks et la vibration restent "
     "tels quels. S'applique avec Appliquer.",
     "Bereitet die Standardbelegung für Tastatur und Gamepad vor. Stick-Einstellungen und Rumble bleiben unverändert. "
     "Gilt ab Übernehmen.",
     "Prepara le assegnazioni predefinite di tastiera e controller. Impostazioni degli stick e vibrazione restano "
     "invariate. Si applica con Applica.",
     "Prepara as atribuições padrão de teclado e controle. Ajustes dos analógicos e vibração permanecem como estão. "
     "Aplica com Aplicar."},
    {"help.ACTION_REPORT_PROBLEM",
     "Creates a diagnostic zip in profile/reports/ with system details, settings and logs. Game files, keys and saves "
     "are not included.",
     "Crea un zip de diagnóstico en profile/reports/ con datos del sistema, ajustes y registros. No incluye archivos "
     "del juego, claves ni partidas.",
     "Crée un zip de diagnostic dans profile/reports/ avec les détails du système, les réglages et les journaux. Les "
     "fichiers du jeu, les clés et les sauvegardes ne sont pas inclus.",
     "Erstellt eine Diagnose-ZIP in profile/reports/ mit Systemdetails, Einstellungen und Protokollen. Spieldateien, "
     "Schlüssel und Spielstände sind nicht enthalten.",
     "Crea uno zip di diagnostica in profile/reports/ con dettagli di sistema, impostazioni e log. File di gioco, "
     "chiavi e salvataggi non sono inclusi.",
     "Cria um zip de diagnóstico em profile/reports/ com detalhes do sistema, ajustes e logs. Arquivos do jogo, chaves "
     "e saves não são incluídos."},
    {"help.MODS",
     "Loads optional romfs file overrides from profile/mods/ in alphabetical order. Disabled by default. Takes effect on "
     "restart.",
     "Carga sobrescrituras opcionales de archivos romfs desde profile/mods/ en orden alfabético. Desactivado de forma "
     "predeterminada. Se aplica al reiniciar.",
     "Charge des remplacements facultatifs de fichiers romfs depuis profile/mods/ par ordre alphabétique. Désactivé "
     "par défaut. Prend effet au redémarrage.",
     "Lädt optionale Überschreibungen von romfs-Dateien aus profile/mods/ in alphabetischer Reihenfolge. "
     "Standardmäßig deaktiviert. Wirkt nach einem Neustart.",
     "Carica sovrascritture opzionali dei file romfs da profile/mods/ in ordine alfabetico. Disattivato per "
     "impostazione predefinita. Ha effetto dopo il riavvio.",
     "Carrega substituições opcionais de arquivos romfs de profile/mods/ em ordem alfabética. Desativado por padrão. "
     "Tem efeito após reiniciar."},

    // ---- Report a problem notice banner (menu.c)
    {"ui.notice.report_ok", "Diagnostic report saved: %s", "Informe de diagnóstico guardado: %s",
     "Rapport de diagnostic enregistré : %s", "Diagnosebericht gespeichert: %s",
     "Rapporto di diagnostica salvato: %s", "Relatório de diagnóstico salvo: %s"},
    {"ui.notice.report_fail", "Could not create the diagnostic report. Check the profile folder.",
     "No se pudo crear el informe de diagnóstico. Revisa la carpeta del perfil.",
     "Impossible de créer le rapport de diagnostic. Vérifiez le dossier de profil.",
     "Der Diagnosebericht konnte nicht erstellt werden. Prüfe den Profilordner.",
     "Impossibile creare il rapporto di diagnostica. Controlla la cartella del profilo.",
     "Não foi possível criar o relatório de diagnóstico. Verifique a pasta do perfil."},

    // ---- why a row has no effect (settings_model.c settings_row_unused)
    {"unused.env", "Controlled by the environment.", "Lo controla el entorno.",
     "Contrôlé par l'environnement.", "Wird von der Umgebung gesteuert.",
     "Controllato dall'ambiente.", "Controlado pelo ambiente."},
    {"unused.borderless_size",
     "Borderless fills your monitor. Choose Windowed or Fullscreen to set a size.",
     "Sin bordes ocupa todo el monitor. Elige Ventana o Pantalla completa para fijar un tamaño.",
     "Sans bordure remplit votre moniteur. Choisissez Fenêtré ou Plein écran pour définir une taille.",
     "Randlos füllt deinen Monitor. Wähle Fenster oder Vollbild, um eine Größe festzulegen.",
     "Senza bordi riempie il monitor. Scegli Finestra o Schermo intero per impostare una dimensione.",
     "Sem bordas preenche o monitor. Escolha Janela ou Tela cheia para definir um tamanho."},
    {"unused.background_input",
     "Turn on Run in background to control the game while another window has focus.",
     "Activa Jugar en segundo plano para controlar el juego desde otra ventana.",
     "Activez Exécuter en arrière-plan pour contrôler le jeu depuis une autre fenêtre.",
     "Schalte Im Hintergrund laufen ein, um das Spiel aus einem anderen Fenster zu steuern.",
     "Attiva Esegui in background per controllare il gioco da un'altra finestra.",
     "Ative Executar em segundo plano para controlar o jogo a partir de outra janela."},
    {"unused.render_scale",
     "The CRAFTED_RENDER_SCALE test override controls the scene.",
     "La variable de prueba CRAFTED_RENDER_SCALE controla la escena.",
     "La variable de test CRAFTED_RENDER_SCALE contrôle la scène.",
     "Die Test-Überschreibung CRAFTED_RENDER_SCALE steuert die Szene.",
     "L'override di test CRAFTED_RENDER_SCALE controlla la scena.",
     "A substituição de teste CRAFTED_RENDER_SCALE controla a cena."},
    {"unused.mouse_camera", "Enable Mouse camera first.", "Activa antes Cámara con ratón.",
     "Activez d'abord Caméra à la souris.", "Aktiviere zuerst Maus-Kamera.",
     "Attiva prima Telecamera con mouse.", "Ative primeiro Câmera com mouse."},
    {"unused.audio_off",
     "Audio output is disabled. Remove CRAFTED_AUDIO=0 from your environment or profile and restart.",
     "El audio está desactivado. Quita CRAFTED_AUDIO=0 del entorno o del perfil y reinicia.",
     "La sortie audio est désactivée. Retirez CRAFTED_AUDIO=0 de votre environnement ou profil et redémarrez.",
     "Die Audioausgabe ist deaktiviert. Entferne CRAFTED_AUDIO=0 aus deiner Umgebung oder deinem Profil und starte neu.",
     "L'uscita audio è disattivata. Rimuovi CRAFTED_AUDIO=0 dall'ambiente o dal profilo e riavvia.",
     "A saída de áudio está desativada. Remova CRAFTED_AUDIO=0 do ambiente ou perfil e reinicie."},
    {"unused.fsr_bilinear", "Not used: the upscaler is bilinear.", "Sin efecto: el reescalado es bilineal.",
     "Non utilisé : la mise à l'échelle est bilinéaire.", "Nicht genutzt: Die Hochskalierung ist bilinear.",
     "Non usato: l'upscaler è bilineare.", "Não usado: o upscaler é bilinear."},
    {"unused.fsr_dlss", "Not used: DLSS does not sharpen.", "Sin efecto: DLSS no aplica nitidez.",
     "Non utilisé : DLSS n'accentue pas la netteté.", "Nicht genutzt: DLSS schärft nicht.",
     "Non usato: DLSS non aumenta la nitidezza.", "Não usado: o DLSS não aumenta a nitidez."},

    // ---- dynamic value pieces built by settings_model.c settings_row_text
    {"fmt.custom_prefix", "Custom (", "Personalizado (",
     "Personnalisé (", "Individuell (", "Personalizzato (", "Personalizado ("},
    {"fmt.display_prefix", "Display (", "Pantalla (",
     "Affichage (", "Anzeige (", "Schermo (", "Exibição ("},
    {"fmt.on_now_prefix", "On, now ", "Sí, ahora ",
     "Oui, maintenant ", "Ein, jetzt ", "Sì, ora ", "Sim, agora "},
    {"fmt.using_fsr1_tail", " (using FSR 1)", " (usa FSR 1)",
     " (avec FSR 1)", " (mit FSR 1)", " (con FSR 1)", " (usando FSR 1)"},
    {"fmt.latest_ready_tail", " (latest ready)", " (la última lista)",
     " (dernière prête)", " (neueste bereit)", " (ultima pronta)", " (mais recente pronta)"},
    {"fmt.unavailable", "(unavailable)", "(no disponible)",
     "(indisponible)", "(nicht verfügbar)", "(non disponibile)", "(indisponível)"},
    {"fmt.unavailable_tail", " (unavailable)", " (no disponible)",
     " (indisponible)", " (nicht verfügbar)", " (non disponibile)", " (indisponível)"},
    {"fmt.got", "%s (got %s)", "%s (se obtuvo %s)",
     "%s (obtenu %s)", "%s (erhalten: %s)", "%s (ottenuto %s)", "%s (obtido %s)"},

    // ---- error panels
    {"err.device_lost.title", "Graphics device lost", "Se perdió el dispositivo gráfico",
     "Périphérique graphique perdu", "Grafikgerät verloren",
     "Dispositivo grafico perso", "Dispositivo gráfico perdido"},
    {"err.device_lost.body",
     "The graphics driver stopped responding (VK_ERROR_DEVICE_LOST). Try lowering the resolution or graphics preset, "
     "or launch with Safe Display enabled. Diagnostic details were written to the log.",
     "El controlador gráfico dejó de responder (VK_ERROR_DEVICE_LOST). Prueba a bajar la resolución o el preajuste "
     "gráfico, o inicia con Pantalla segura activada. Los detalles de diagnóstico se guardaron en el registro.",
     "Le pilote graphique ne répond plus (VK_ERROR_DEVICE_LOST). Essayez de baisser la résolution ou le préréglage "
     "graphique, ou lancez avec Affichage sûr activé. Les détails de diagnostic ont été écrits dans le journal.",
     "Der Grafiktreiber reagiert nicht mehr (VK_ERROR_DEVICE_LOST). Versuche, die Auflösung oder das Grafik-Preset zu "
     "senken, oder starte mit aktivierter Sicherer Anzeige. Diagnosedetails wurden ins Protokoll geschrieben.",
     "Il driver grafico non risponde più (VK_ERROR_DEVICE_LOST). Prova ad abbassare la risoluzione o il profilo "
     "grafico, o avvia con Visualizzazione sicura attiva. I dettagli di diagnostica sono stati scritti nel log.",
     "O driver gráfico parou de responder (VK_ERROR_DEVICE_LOST). Tente baixar a resolução ou a predefinição gráfica, "
     "ou inicie com Exibição segura ativada. Os detalhes de diagnóstico foram gravados no log."},
    {"err.unsupported_build",
     "Unsupported game build: exefs/main has an unknown Build ID. Only Yoshi's Crafted World version 1.0.1 is "
     "supported. Use the 1.0.1 update files and try again.",
     "Compilación del juego no compatible: exefs/main tiene un Build ID desconocido. Solo se admite la versión 1.0.1 "
     "de Yoshi's Crafted World. Usa los archivos de actualización 1.0.1 e inténtalo de nuevo.",
     "Version du jeu non prise en charge : exefs/main a un Build ID inconnu. Seule la version 1.0.1 de Yoshi's Crafted "
     "World est prise en charge. Utilisez les fichiers de mise à jour 1.0.1 et réessayez.",
     "Nicht unterstützte Spielversion: exefs/main hat eine unbekannte Build ID. Nur Yoshi's Crafted World Version "
     "1.0.1 wird unterstützt. Verwende die Dateien des Updates 1.0.1 und versuche es erneut.",
     "Versione del gioco non supportata: exefs/main ha un Build ID sconosciuto. È supportata solo la versione 1.0.1 di "
     "Yoshi's Crafted World. Usa i file di aggiornamento 1.0.1 e riprova.",
     "Compilação do jogo não suportada: exefs/main tem um Build ID desconhecido. Apenas a versão 1.0.1 de Yoshi's "
     "Crafted World é suportada. Use os arquivos de atualização 1.0.1 e tente novamente."},
};

static inline int locale_entry_count(void) { return (int)(sizeof locale_table / sizeof locale_table[0]); }
static inline const LocaleEntry *locale_entry_at(int i) {
    return i >= 0 && i < locale_entry_count() ? &locale_table[i] : NULL;
}

// 1 when tag starts with the two-letter code (any case), followed by end, '-' or '_'.
static inline int locale_tag_is(const char *tag, const char *code2) {
    if (!tag || !tag[0] || !code2) return 0;
    char a = tag[0], b = tag[1];
    if (a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
    if (b >= 'A' && b <= 'Z') b = (char)(b - 'A' + 'a');
    return a == code2[0] && b == code2[1] && (tag[2] == 0 || tag[2] == '-' || tag[2] == '_');
}

// 1 when tag is Spanish ("es", "es-ES", "es-419", "es_MX", any case).
static inline int locale_is_spanish_tag(const char *tag) { return locale_tag_is(tag, "es"); }

// The locale named by a BCP 47 style tag ("es-419", "fr-CA", "pt_BR", any case); unknown tags read as English.
static inline int locale_from_tag(const char *tag) {
    if (locale_tag_is(tag, "es")) return LOCALE_ES;
    if (locale_tag_is(tag, "fr")) return LOCALE_FR;
    if (locale_tag_is(tag, "de")) return LOCALE_DE;
    if (locale_tag_is(tag, "it")) return LOCALE_IT;
    if (locale_tag_is(tag, "pt")) return LOCALE_PT_BR;
    return LOCALE_EN;
}

// The locale named by an explicit CRAFTED_UI_LANG value, or -1 when the value names none of the supported languages.
static inline int locale_from_ui_tag(const char *tag) {
    if (!tag || !tag[0]) return -1;
    if (locale_tag_is(tag, "en") || cfg_ci_eq(tag, "english") || cfg_ci_eq(tag, "eng")) return LOCALE_EN;
    if (locale_tag_is(tag, "es") || cfg_ci_eq(tag, "spanish") || cfg_ci_eq(tag, "espanol") ||
        cfg_ci_eq(tag, "español") || cfg_ci_eq(tag, "castellano") || cfg_ci_eq(tag, "esp"))
        return LOCALE_ES;
    if (locale_tag_is(tag, "fr") || cfg_ci_eq(tag, "french") || cfg_ci_eq(tag, "francais") ||
        cfg_ci_eq(tag, "français") || cfg_ci_eq(tag, "fra"))
        return LOCALE_FR;
    if (locale_tag_is(tag, "de") || cfg_ci_eq(tag, "german") || cfg_ci_eq(tag, "deutsch") ||
        cfg_ci_eq(tag, "deu") || cfg_ci_eq(tag, "ger"))
        return LOCALE_DE;
    if (locale_tag_is(tag, "it") || cfg_ci_eq(tag, "italian") || cfg_ci_eq(tag, "italiano") ||
        cfg_ci_eq(tag, "ita"))
        return LOCALE_IT;
    if (locale_tag_is(tag, "pt") || cfg_ci_eq(tag, "portuguese") || cfg_ci_eq(tag, "portugues") ||
        cfg_ci_eq(tag, "português") || cfg_ci_eq(tag, "brazilian"))
        return LOCALE_PT_BR;
    return -1;
}

// The interface language from an explicit UI language (CRAFTED_UI_LANG), the game language (CRAFTED_LANG) and the
// operating system's UI language tag, in that order. Pure: tests and the launcher can call it without cfg state.
static inline int locale_resolve(const char *ui_lang, const char *game_lang, const char *os_tag) {
    if (ui_lang && *ui_lang && !cfg_ci_eq(ui_lang, "auto")) {
        int ui = locale_from_ui_tag(ui_lang);
        if (ui >= 0) return ui;
    }
    if (game_lang && *game_lang && !cfg_ci_eq(game_lang, "auto")) return locale_from_tag(game_lang);
    return locale_from_tag(os_tag);
}

// The live interface language of this process (see the top of the file). Safe to call on every paint.
static inline int locale_lang(void) {
    return locale_resolve(cfg_value("CRAFTED_UI_LANG"), cfg_value("CRAFTED_LANG"), plat_ui_language());
}

static inline const char *locale_language_code(void) {
    switch (locale_lang()) {
    case LOCALE_ES: return "es";
    case LOCALE_FR: return "fr";
    case LOCALE_DE: return "de";
    case LOCALE_IT: return "it";
    case LOCALE_PT_BR: return "pt-br";
    default: return "en";
    }
}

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

// The entry's text in lang; a missing or empty translation falls back to English, an entry without text to fallback.
static inline const char *locale_pick(const LocaleEntry *e, int lang, const char *fallback) {
    if (!e) return fallback;
    const char *text = NULL;
    switch (lang) {
    case LOCALE_ES: text = e->es; break;
    case LOCALE_FR: text = e->fr; break;
    case LOCALE_DE: text = e->de; break;
    case LOCALE_IT: text = e->it; break;
    case LOCALE_PT_BR: text = e->pt_br; break;
    default: break;
    }
    if (text && *text) return text;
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
    return lang == LOCALE_EN || lang < 0 || lang >= LOCALE_COUNT ? "" : NULL;
}

static inline const char *locale_help(const char *cfg_key, const char *fallback_en) {
    return locale_help_in(locale_lang(), cfg_key, fallback_en);
}

// A row's value as settings_model.c settings_row_text builds it, translated into lang. Dynamic states keep their
// numbers and translate the words and choice names around them ("On, now 75%", "Custom (117 FPS)", "Fullscreen (got
// Borderless)", "3 (unavailable)"). English returns v unchanged.
static inline const char *locale_value_in(const char *v, char *buf, size_t cap, int lang) {
    if (!v) v = "";
    if (lang <= LOCALE_EN || lang >= LOCALE_COUNT) return v;
    size_t n = strlen(v);

    static const char *const heads[] = {"fmt.on_now_prefix", "fmt.custom_prefix", "fmt.display_prefix"};
    for (unsigned i = 0; i < sizeof heads / sizeof *heads; i++) {
        const LocaleEntry *e = locale_find_key(heads[i]);
        size_t h = e ? strlen(e->en) : 0;
        if (h && !strncmp(v, e->en, h)) {
            snprintf(buf, cap, "%s%s", locale_pick(e, lang, e->en), v + h);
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
            snprintf(buf, cap, "%s%s", locale_en_in(lang, name), locale_pick(e, lang, e->en));
            return buf;
        }
    }
    const char *got = strstr(v, " (got ");
    if (got && n && v[n - 1] == ')') {
        const LocaleEntry *g = locale_find_key("fmt.got");
        char asked[96], given[96];
        snprintf(asked, sizeof asked, "%.*s", (int)(got - v), v);
        snprintf(given, sizeof given, "%.*s", (int)(v + n - 1 - (got + 6)), got + 6);
        snprintf(buf, cap, locale_pick(g, lang, g ? g->en : "%s (got %s)"), locale_en_in(lang, asked),
                 locale_en_in(lang, given));
        return buf;
    }
    const LocaleEntry *e = locale_find_en(v);
    return e ? locale_pick(e, lang, v) : v;
}

static inline const char *locale_value(const char *v, char *buf, size_t cap) {
    return locale_value_in(v, buf, cap, locale_lang());
}
