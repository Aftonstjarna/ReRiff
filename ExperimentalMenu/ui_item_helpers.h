/* Typed accessors for native Game.exe elUIItem / gaMenu fields. */
static inline int ui_item_id(const void *item) {
    return ((const int *)item)[2];
}
static inline void ui_item_set_id(void *item, int id) {
    ((int *)item)[2] = id;
}
static inline float ui_item_x(const void *item) {
    return ((const float *)item)[8];
}
static inline float ui_item_y(const void *item) {
    return ((const float *)item)[9];
}
static inline float ui_item_width(const void *item) {
    return ((const float *)item)[12];
}
static inline float ui_item_height(const void *item) {
    return ((const float *)item)[13];
}
static inline void ui_item_set_size(void *item, float w, float h) {
    ((float *)item)[12] = w;
    ((float *)item)[13] = h;
}
static inline void ui_item_set_priority(void *item, int prio) {
    ((int *)item)[15] = prio;
}
static inline DWORD ui_item_shortcut(const void *item) {
    return *(const DWORD *)((const BYTE *)item + 64);
}
static inline void ui_item_set_shortcut(void *item, DWORD mask) {
    *(DWORD *)((BYTE *)item + 64) = mask;
}
static inline int ui_item_confirm_mask(const void *item) {
    return ((const int *)item)[18];
}
static inline void ui_item_set_confirm_mask(void *item, int mask) {
    ((int *)item)[18] = mask;
}
static inline DWORD ui_item_input_mask(const void *item) {
    return *(const DWORD *)((const BYTE *)item + 76);
}
static inline BYTE ui_item_flags(const void *item) {
    return *((const BYTE *)item + 372);
}
static inline void ui_item_set_nav(void *item, int up, int down, int left, int right) {
    ((int *)item)[38] = 1;
    ((int *)item)[39] = up;
    ((int *)item)[40] = down;
    ((int *)item)[41] = left;
    ((int *)item)[42] = right;
}
static inline void ui_item_set_vertical_nav(void *item, int up, int down) {
    ui_item_set_nav(item, up, down, -1, -1);
}
static inline void ui_item_add_to_screen(void *screen, void *item) {
    ((int *)item)[1]++;
    add_screen(screen, item);
}
static inline void ui_item_remove_from_screen(void *screen, void *item) {
    ((int *)item)[1]++;
    remove_screen(screen, item);
}
static inline int ui_menu_focus_id(const void *menu) {
    return ((const int *)menu)[11];
}
static inline void *ui_menu_screen(const void *menu) {
    return ((void *const *)menu)[46];
}
static inline DWORD ui_menu_screen_mask(const void *menu) {
    return *(const DWORD *)((const BYTE *)ui_menu_screen(menu) + 40);
}
static inline void ui_menu_keep_focus(void *menu, int id) {
    focus_row(menu, id);
    ((InputFn)(*(void ***)menu)[25])(menu, id);
}
