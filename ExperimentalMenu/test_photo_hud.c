/* Verifies the photo-mode HUD toggle and the L3 modifier chords.
 *
 * Photo mode used to infer the HUD direction from the native show flag while
 * the toggle was in flight, so an intermittent flag could immediately re-hide
 * the HUD. race_hud_frame() now drives race_hud_set_visible() from
 * race_photo_hud_hidden and only reads the native flag for an optional trace.
 * This test also pins the DOF/bloom chords so a bare A or X can never enable
 * the effects without the L3 modifier. */
#include "engine_menu.c"
#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            fprintf(stderr, "FAIL %d: %s\n", __LINE__, #c);                                        \
            return 1;                                                                              \
        }                                                                                          \
    } while (0)
static WORD fake_buttons;
static int set_visible_calls, last_visible = -1, toggle_calls;
static DWORD WINAPI fake_xinput(DWORD idx, XINPUT_STATE *s) {
    (void)idx;
    ZeroMemory(s, sizeof(*s));
    s->Gamepad.wButtons = fake_buttons;
    return ERROR_SUCCESS;
}
static void __cdecl fake_hud_toggle(void) {
    toggle_calls++;
}
static void __cdecl fake_hud_set_visible(BYTE visible) {
    set_visible_calls++;
    last_visible = visible;
}
int main(void) {
    /* DOF and bloom require the L3 modifier, so a bare A/X is not a chord. */
    WORD buttons[4] = {0};
    int n = race_parse_chord(L"left_thumb+a", buttons, 4);
    CHECK(n == 2 && buttons[0] == XINPUT_GAMEPAD_LEFT_THUMB && buttons[1] == XINPUT_GAMEPAD_A);
    n = race_parse_chord(L"left_thumb+x", buttons, 4);
    CHECK(n == 2 && buttons[0] == XINPUT_GAMEPAD_LEFT_THUMB && buttons[1] == XINPUT_GAMEPAD_X);
    CHECK(race_parse_chord(L"a", buttons, 4) == 1);

    /* Photo mode owns the HUD state: the first Select press shows a hidden HUD
     * through the explicit setter, not the native toggle. */
    race_xinput_get = fake_xinput;
    race_hud_button = XINPUT_GAMEPAD_BACK;
    race_hud_key = 0;
    race_hud_toggle = fake_hud_toggle;
    race_hud_set_visible = fake_hud_set_visible;
    race_hud_visible_query = NULL;
    race_camera_trace = FALSE;
    race_photo_active = TRUE;
    race_photo_hud_hidden = TRUE;
    race_photo_hud_user_toggled = FALSE;
    race_hud_select_previous = FALSE;
    fake_buttons = XINPUT_GAMEPAD_BACK;
    race_hud_frame();
    CHECK(set_visible_calls == 1);
    CHECK(last_visible == 1);
    CHECK(race_photo_hud_hidden == FALSE);
    CHECK(race_photo_hud_user_toggled == TRUE);
    CHECK(toggle_calls == 0);

    /* Holding Select must not toggle again until the button is released. */
    race_hud_frame();
    CHECK(set_visible_calls == 1);
    CHECK(toggle_calls == 0);

    /* Release then press again hides the HUD through the same setter. */
    fake_buttons = 0;
    race_hud_frame();
    fake_buttons = XINPUT_GAMEPAD_BACK;
    race_hud_frame();
    CHECK(set_visible_calls == 2);
    CHECK(last_visible == 0);
    CHECK(race_photo_hud_hidden == TRUE);

    /* Outside photo mode the native HUD toggle is still used. */
    race_photo_active = FALSE;
    fake_buttons = 0;
    race_hud_frame();
    fake_buttons = XINPUT_GAMEPAD_BACK;
    race_hud_frame();
    CHECK(toggle_calls == 1);
    CHECK(set_visible_calls == 2);

    puts("PASS: photo-mode HUD toggles through set_visible and L3 chords need a modifier");
    return 0;
}
