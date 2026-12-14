/* Typed accessors for native Game.exe elUIItem / gaMenu fields. */
#include "game_layouts.h"

static inline int ui_item_id(const void *item) {
    return ((const RrUiItem *)item)->id;
}
static inline void ui_item_set_id(void *item, int id) {
    ((RrUiItem *)item)->id = id;
}
static inline float ui_item_x(const void *item) {
    return ((const RrUiItem *)item)->x;
}
static inline float ui_item_y(const void *item) {
    return ((const RrUiItem *)item)->y;
}
static inline float ui_item_width(const void *item) {
    return ((const RrUiItem *)item)->width;
}
static inline float ui_item_height(const void *item) {
    return ((const RrUiItem *)item)->height;
}
static inline void ui_item_set_size(void *item, float w, float h) {
    RrUiItem *it = (RrUiItem *)item;
    it->width = w;
    it->height = h;
}
static inline void ui_item_set_priority(void *item, int prio) {
    ((RrUiItem *)item)->priority = prio;
}
static inline DWORD ui_item_shortcut(const void *item) {
    return ((const RrUiItem *)item)->shortcut_mask;
}
static inline void ui_item_set_shortcut(void *item, DWORD mask) {
    ((RrUiItem *)item)->shortcut_mask = mask;
}
static inline int ui_item_confirm_mask(const void *item) {
    return ((const RrUiItem *)item)->confirm_mask;
}
static inline void ui_item_set_confirm_mask(void *item, int mask) {
    ((RrUiItem *)item)->confirm_mask = mask;
}
static inline DWORD ui_item_input_mask(const void *item) {
    return ((const RrUiItem *)item)->input_mask;
}
static inline void ui_item_set_input_mask(void *item, DWORD mask) {
    ((RrUiItem *)item)->input_mask = mask;
}
static inline BYTE ui_item_flags(const void *item) {
    return (BYTE)(((const RrUiItem *)item)->flags);
}
static inline BOOL ui_item_visible(const void *item) {
    return (((const RrUiItem *)item)->flags & 1U) != 0;
}
static inline void ui_item_set_flag(void *item, uint32_t bit) {
    ((RrUiItem *)item)->flags |= bit;
}
static inline void ui_item_children(const void *item, void ***begin, void ***end) {
    const RrUiItem *it = (const RrUiItem *)item;
    *begin = it->children_begin;
    *end = it->children_end;
}
static inline void *ui_item_nav_ptr(void *item) {
    return &((RrUiItem *)item)->nav_enabled;
}
static inline void ui_item_set_nav(void *item, int up, int down, int left, int right) {
    RrUiItem *it = (RrUiItem *)item;
    it->nav_enabled = 1;
    it->nav_up = up;
    it->nav_down = down;
    it->nav_left = left;
    it->nav_right = right;
}
static inline void ui_item_set_vertical_nav(void *item, int up, int down) {
    ui_item_set_nav(item, up, down, -1, -1);
}
static inline void ui_item_add_to_screen(void *screen, void *item) {
    ((RrUiItem *)item)->ref_count++;
    add_screen(screen, item);
}
static inline void ui_item_remove_from_screen(void *screen, void *item) {
    ((RrUiItem *)item)->ref_count++;
    remove_screen(screen, item);
}
static inline int ui_menu_focus_id(const void *menu) {
    return ((const RrUiMenu *)menu)->focus_id;
}
static inline void *ui_menu_screen(const void *menu) {
    return ((const RrUiMenu *)menu)->screen;
}
static inline DWORD ui_screen_input_mask(const void *screen) {
    return ((const RrUiScreen *)screen)->input_mask;
}
static inline void *ui_screen_focused_item(const void *screen) {
    return ((const RrUiScreen *)screen)->focused_item;
}
static inline void *ui_screen_root_item(const void *screen) {
    return ((const RrUiScreen *)screen)->root_item;
}
static inline DWORD ui_menu_screen_mask(const void *menu) {
    return ((const RrUiMenu *)menu)->screen->input_mask;
}
static inline void ui_menu_keep_focus(void *menu, int id) {
    focus_row(menu, id);
    ((InputFn)((const RrUiMenu *)menu)->vtable[25])(menu, id);
}
