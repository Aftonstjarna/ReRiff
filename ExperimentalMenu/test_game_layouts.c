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
    CHECK(offsetof(RrUiItem, id) == 0x08);
    CHECK(offsetof(RrUiItem, x) == 0x20);
    CHECK(offsetof(RrUiItem, width) == 0x30);
    CHECK(offsetof(RrUiItem, shortcut_mask) == 0x40);
    CHECK(offsetof(RrUiItem, flags) == 0x174);
    CHECK(offsetof(RrUiScreen, focused_item) == 0x14);
    CHECK(offsetof(RrUiMenu, screen) == 0xb8);
    CHECK(offsetof(RrGraphicsBackend, presentation_interval) == 0x1ec);
    CHECK(offsetof(RrGraphicsBackend, last_frame_ms) == 0xb90);
    CHECK(offsetof(RrGraphicsDevice, active_slot) == 0x2cd0);
    CHECK(offsetof(RrDecodeWorkerThread, path) == 0x20);
    CHECK(offsetof(RrDecodeWorkerThread, input_buf) == 0x44);
    CHECK(offsetof(RrDecodeWorkerThread, title) == 0x4c);
    CHECK(offsetof(RrDecodeWorkerThread, artist) == 0x14c);

    puts("PASS: game_layouts");
    return 0;
}
