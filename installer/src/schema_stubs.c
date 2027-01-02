// No-op hooks for compiling runtime/settings_schema.c into the launcher (SETTINGS_TABLE_ONLY).
void wsys_apply_display(void) {}
void gfx_window_mark_dirty(void) {}
void gfx_res_apply(void) {}
void audio_apply_volume(void) {}
void input_apply_background(void) {}
void input_apply_sticks(void) {}
void input_apply_camera(void) {}
void input_select_controller(void) {}
void input_apply_rumble(void) {}
void settings_bind_reset(void) {}
void settings_ui_reset_tab(void) {}
void settings_ui_map_open(void) {}
int gfx_upscaler_failed(void) { return 0; }
void rt_log(const char *fmt, ...) { (void)fmt; }
