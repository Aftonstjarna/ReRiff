/* Recent Tracks limit selector state and INI persistence for the Graphics menu. */
#define RECENT_LIMIT_ID 1607
#define RECENT_LEFT_ID 1608
#define RECENT_RIGHT_ID 1609
static void *recent_limit_label, *recent_limit_left, *recent_limit_right, *recent_limit_restart;
static int recent_limit_pending, recent_limit_saved;
static const int recent_limit_values[] = {0, 20, 50, 100};
static int recent_limit_index(int value) {
    for (int i = 0; i < 4; i++)
        if (recent_limit_values[i] == value)
            return i;
    return 0;
}
static void recent_limit_art(void) {
    if (!recent_limit_label)
        return;
    WCHAR text[64];
    if (recent_limit_pending)
        _snwprintf(text, 64, L"RECENT TRACKS: %d", recent_limit_pending);
    else
        wcscpy(text, L"RECENT TRACKS: ALL");
    float width = ui_item_width(recent_limit_label), height = ui_item_height(recent_limit_label);
    raw_text(recent_limit_label, text);
    ui_item_set_size(recent_limit_label, width, height);
}
static void recent_limit_init_state(void *menu) {
    (void)menu;
    recent_limit_pending = recent_limit_saved = recent_limit_values[recent_limit_index(
        (int)GetPrivateProfileIntW(L"graphics", L"recent_tracks_limit", 0, config_path))];
}
static void recent_limit_step(void *menu, int dir) {
    (void)menu;
    recent_limit_pending =
        recent_limit_values[(recent_limit_index(recent_limit_pending) + (dir < 0 ? 3 : 1)) % 4];
}
static BOOL recent_limit_is_dirty(void *menu) {
    (void)menu;
    return recent_limit_pending != recent_limit_saved;
}
static void recent_limit_discard(void *menu) {
    (void)menu;
    recent_limit_pending = recent_limit_saved;
}
static BOOL recent_limit_save(void) {
    WCHAR value[16];
    _snwprintf(value, 16, L"%d", recent_limit_pending);
    if (!WritePrivateProfileStringW(L"graphics", L"recent_tracks_limit", value, config_path))
        return FALSE;
    recent_limit_saved = recent_limit_pending;
    return TRUE;
}
