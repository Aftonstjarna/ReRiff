#include <windows.h>
#include <stdio.h>
#include <string.h>

#include "game_layouts.h"

#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            fprintf(stderr, "FAIL %d: %s\n", __LINE__, #c);                                        \
            return 1;                                                                              \
        }                                                                                          \
    } while (0)

int main(void) {
    RrInlineNarrowText inline_text;
    memset(&inline_text, 0, sizeof(inline_text));
    memcpy(inline_text.storage.inline_buf, "song.flac", 10);
    inline_text.length = 9;
    inline_text.capacity = 15;
    CHECK(strcmp(rr_inline_narrow_cstr(&inline_text), "song.flac") == 0);

    const char *long_path = "C:\\Music\\Collection\\Example_Artist\\Long_Track_Name.flac";
    RrInlineNarrowText heap_text;
    memset(&heap_text, 0, sizeof(heap_text));
    heap_text.storage.heap_ptr = long_path;
    heap_text.length = (uint32_t)strlen(long_path);
    heap_text.capacity = 63;
    CHECK(rr_inline_narrow_cstr(&heap_text) == long_path);
    CHECK(rr_inline_narrow_cstr(NULL) == NULL);

    CHECK(sizeof(RrInlineNarrowText) == 0x18);
    CHECK(sizeof(RrDecodeWorkerThread) == 0x24c);
    CHECK(sizeof(RrAudioDecoderVtbl) == 40);
    CHECK(sizeof(RrFontGlyph) == 0x2c);
    CHECK(offsetof(RrUiItem, id) == 0x08);
    CHECK(offsetof(RrUiItem, x) == 0x20);
    CHECK(offsetof(RrUiItem, width) == 0x30);
    CHECK(offsetof(RrUiItem, shortcut_mask) == 0x40);
    CHECK(offsetof(RrUiItem, flags) == 0x174);
    CHECK(offsetof(RrUiItem, children_begin) == 0x178);
    CHECK(offsetof(RrUiItem, children_end) == 0x17c);
    CHECK(offsetof(RrUiItem, font_object) == 0x1cc);
    CHECK(offsetof(RrUiSpriteManager, definitions) == 0x0c);
    CHECK(offsetof(RrUiSpriteManager, definition_count) == 0x10);
    CHECK(offsetof(RrFont, begin) == 0x28);
    CHECK(offsetof(RrFont, alternate) == 0x68);
    CHECK(offsetof(RrUiScreen, focused_item) == 0x14);
    CHECK(offsetof(RrUiMenu, screen) == 0xb8);
    CHECK(offsetof(RrGraphicsBackend, d3d_device) == 0x78);
    CHECK(offsetof(RrGraphicsBackend, presentation_interval) == 0x1ec);
    CHECK(offsetof(RrGraphicsBackend, last_frame_ms) == 0xb90);
    CHECK(offsetof(RrGraphicsDevice, active_slot) == 0x2cd0);
    CHECK(offsetof(RrDecodeWorkerThread, path) == 0x20);
    CHECK(offsetof(RrDecodeWorkerThread, input_buf) == 0x44);
    CHECK(offsetof(RrDecodeWorkerThread, title) == 0x4c);
    CHECK(offsetof(RrDecodeWorkerThread, artist) == 0x14c);
    CHECK(offsetof(RrSceneVisual, visible) == 0x14);
    CHECK(offsetof(RrSceneVisual, model_token) == 0x24);
    CHECK(offsetof(RrSceneVisual, position) == 0x4c);
    CHECK(offsetof(RrSceneVisual, render_mask) == 0x80);
    CHECK(offsetof(RrSceneVisual, cull_flags) == 0x89);
    CHECK(offsetof(RrTrackTracker, track_length) == 0x74);
    CHECK(offsetof(RrTrackTracker, distance) == 0x78);
    CHECK(offsetof(RrRaceManager, pace_marker) == 0x04);
    CHECK(offsetof(RrRaceManager, paused) == 0x0c);
    CHECK(offsetof(RrCameraSet, active_mode) == 0x2c);
    CHECK(offsetof(RrCameraSet, auto_switch) == 0x50);
    CHECK(offsetof(RrCameraSet, pending_mode) == 0x64);
    CHECK(offsetof(RrCameraSet, pending_transition) == 0x6c);
    CHECK(offsetof(RrGameCamera, fov) == 0x30);
    CHECK(offsetof(RrGameCamera, transform) == 0x38);
    CHECK(offsetof(RrGameCamera, look_target) == 0xc8);
    CHECK(offsetof(RrGameCamera, orbit_yaw) == 0xdc);
    CHECK(offsetof(RrRenderCamera, far_clip) == 0x0c);
    CHECK(offsetof(RrRenderCamera, view_matrix) == 0x44);
    CHECK(offsetof(RrAudioManager, music_source) == 0x64);
    CHECK(offsetof(RrAudioManager, music_paused) == 0x6d);

    puts("PASS: game_layouts");
    return 0;
}
