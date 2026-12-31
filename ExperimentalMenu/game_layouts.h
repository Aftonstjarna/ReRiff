#ifndef RERIFF_GAME_LAYOUTS_H
#define RERIFF_GAME_LAYOUTS_H

/* Canonical 32-bit Game.exe struct layouts and RVAs derived from
 * RiffRacerDecomp/Decomp/recovered/subsystems/ for hash-pinned Game.exe
 * (SHA-256 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2). */
#include <stddef.h>
#include <stdint.h>

#define RR_LAYOUT_ASSERT(expr, msg) _Static_assert(expr, msg)

RR_LAYOUT_ASSERT(sizeof(void *) == 4, "Game.exe layouts require 32-bit pointers");

/* Graphics & UI RVAs (image base 0x400000). */
#define RR_RVA_GRAPHICS_BACKEND_PTR 0x7fcc44U
#define RR_RVA_VSYNC_PERIOD_VSLOT 0x5fbf58U
#define RR_RVA_VSYNC_PERIOD_FN 0x92a50U
#define RR_RVA_VSYNC_CASE2_FN 0xa1cd0U
#define RR_RVA_VSYNC_CASE2_SAMPLE_CMP 0xa1d22U
#define RR_RVA_VSYNC_PACE_SITE 0xa1528U
#define RR_RVA_VSYNC_PACE_RESUME 0xa17c5U
#define RR_RVA_VSYNC_DEVICE_FPS_SITE 0x91b44U
#define RR_RVA_VSYNC_ANIM_FPS_SITE 0x1153a0U
#define RR_RVA_UI_SCREEN_TICK_FN 0x8ec40U
#define RR_RVA_UI_DIR_REPEAT_SITE 0x8f10eU
#define RR_RVA_UI_ITEM_REPEAT_SITE 0x8f3e2U

/* Audio decode worker & codec RVAs (image base 0x400000). */
#define RR_RVA_DECODE_WORKER_DISPATCH 0x8d9c0U
#define RR_RVA_DECODE_MP3_BUFFER 0xf87e0U
#define RR_RVA_DECODE_OGG_BUFFER 0xf8a90U
#define RR_RVA_DECODE_FLAC_BUFFER 0xf9080U
#define RR_RVA_OGG_RESAMPLE_CREATE 0x1623e0U
#define RR_RVA_OGG_RESAMPLE_PROCESS 0x162630U
#define RR_RVA_OPERATOR_NEW_ARRAY 0x4f87c8U
#define RR_RVA_IAT_OPERATOR_DELETE_ARRAY 0x52d4a0U
#define RR_RVA_IAT_FREE 0x52d3a4U

/* Inline narrow-string buffer matching rr::recovered::InlineNarrowText (0x18 bytes). */
typedef struct RrInlineNarrowText {
    union {
        char inline_buf[16];
        const char *heap_ptr;
    } storage;         /* +0x00 (heap_ptr when capacity >= 16) */
    uint32_t length;   /* +0x10 */
    uint32_t capacity; /* +0x14 */
} RrInlineNarrowText;

RR_LAYOUT_ASSERT(offsetof(RrInlineNarrowText, storage) == 0x00, "RrInlineNarrowText.storage");
RR_LAYOUT_ASSERT(offsetof(RrInlineNarrowText, length) == 0x10, "RrInlineNarrowText.length");
RR_LAYOUT_ASSERT(offsetof(RrInlineNarrowText, capacity) == 0x14, "RrInlineNarrowText.capacity");
RR_LAYOUT_ASSERT(sizeof(RrInlineNarrowText) == 0x18, "RrInlineNarrowText size");

static inline const char *rr_inline_narrow_cstr(const RrInlineNarrowText *s) {
    if (!s)
        return NULL;
    return s->capacity >= 16U ? s->storage.heap_ptr : s->storage.inline_buf;
}

/* Native elUIItem prefix matching rr::recovered::ui::UiItem offsets. */
typedef struct RrUiItem {
    void *vtable;           /* +0x00 */
    int32_t ref_count;      /* +0x04 */
    int32_t id;             /* +0x08 (kUiItemIdOffset) */
    uint32_t field_0c;      /* +0x0c */
    uint32_t state;         /* +0x10 */
    uint32_t word_14;       /* +0x14 */
    void *parent;           /* +0x18 */
    void *owner_1c;         /* +0x1c */
    float x;                /* +0x20 (kUiItemPosOffset) */
    float y;                /* +0x24 */
    float result_x;         /* +0x28 */
    float result_y;         /* +0x2c */
    float width;            /* +0x30 (kUiItemSizeOffset) */
    float height;           /* +0x34 */
    uint32_t anchor;        /* +0x38 */
    int32_t priority;       /* +0x3c */
    uint32_t shortcut_mask; /* +0x40 (kUiItemButtonId40Offset) */
    uint32_t word_44;       /* +0x44 */
    int32_t confirm_mask;   /* +0x48 */
    uint32_t input_mask;    /* +0x4c */
    uint8_t _pad_50[0x48];  /* +0x50..+0x97 */
    int32_t nav_enabled;    /* +0x98 */
    int32_t nav_up;         /* +0x9c */
    int32_t nav_down;       /* +0xa0 */
    int32_t nav_left;       /* +0xa4 */
    int32_t nav_right;      /* +0xa8 */
    float scale_x;          /* +0xac */
    float scale_y;          /* +0xb0 */
    uint8_t _pad_b4[0xbc];  /* +0xb4..+0x16f */
    uint32_t dirty_flags;   /* +0x170 (kUiItemDirtyFlagsOffset) */
    uint32_t flags;         /* +0x174 (kUiItemFlagsOffset) */
    void **children_begin;        /* +0x178 (kUiItemChildrenOffset) */
    void **children_end;          /* +0x17c */
    void **children_capacity_end; /* +0x180 */
    uint8_t _pad_184[0x48];       /* +0x184..+0x1cb */
    void *font_object;            /* +0x1cc (kUiItemFontObjectOffset) */
} RrUiItem;

RR_LAYOUT_ASSERT(offsetof(RrUiItem, id) == 0x08, "RrUiItem.id");
RR_LAYOUT_ASSERT(offsetof(RrUiItem, parent) == 0x18, "RrUiItem.parent");
RR_LAYOUT_ASSERT(offsetof(RrUiItem, x) == 0x20, "RrUiItem.x");
RR_LAYOUT_ASSERT(offsetof(RrUiItem, y) == 0x24, "RrUiItem.y");
RR_LAYOUT_ASSERT(offsetof(RrUiItem, width) == 0x30, "RrUiItem.width");
RR_LAYOUT_ASSERT(offsetof(RrUiItem, height) == 0x34, "RrUiItem.height");
RR_LAYOUT_ASSERT(offsetof(RrUiItem, shortcut_mask) == 0x40, "RrUiItem.shortcut_mask");
RR_LAYOUT_ASSERT(offsetof(RrUiItem, confirm_mask) == 0x48, "RrUiItem.confirm_mask");
RR_LAYOUT_ASSERT(offsetof(RrUiItem, input_mask) == 0x4c, "RrUiItem.input_mask");
RR_LAYOUT_ASSERT(offsetof(RrUiItem, nav_enabled) == 0x98, "RrUiItem.nav_enabled");
RR_LAYOUT_ASSERT(offsetof(RrUiItem, nav_up) == 0x9c, "RrUiItem.nav_up");
RR_LAYOUT_ASSERT(offsetof(RrUiItem, nav_down) == 0xa0, "RrUiItem.nav_down");
RR_LAYOUT_ASSERT(offsetof(RrUiItem, nav_left) == 0xa4, "RrUiItem.nav_left");
RR_LAYOUT_ASSERT(offsetof(RrUiItem, nav_right) == 0xa8, "RrUiItem.nav_right");
RR_LAYOUT_ASSERT(offsetof(RrUiItem, scale_x) == 0xac, "RrUiItem.scale_x");
RR_LAYOUT_ASSERT(offsetof(RrUiItem, dirty_flags) == 0x170, "RrUiItem.dirty_flags");
RR_LAYOUT_ASSERT(offsetof(RrUiItem, flags) == 0x174, "RrUiItem.flags");
RR_LAYOUT_ASSERT(offsetof(RrUiItem, children_begin) == 0x178, "RrUiItem.children_begin");
RR_LAYOUT_ASSERT(offsetof(RrUiItem, children_end) == 0x17c, "RrUiItem.children_end");
RR_LAYOUT_ASSERT(offsetof(RrUiItem, children_capacity_end) == 0x180,
                 "RrUiItem.children_capacity_end");
RR_LAYOUT_ASSERT(offsetof(RrUiItem, font_object) == 0x1cc, "RrUiItem.font_object");

/* Native elUI sprite descriptor table matching rr::recovered::ui::UiSpriteManager. */
typedef struct RrUiSpriteManager {
    uint8_t _pad_00[0x0c];
    void *definitions;         /* +0x0c */
    uint32_t definition_count; /* +0x10 */
} RrUiSpriteManager;

RR_LAYOUT_ASSERT(offsetof(RrUiSpriteManager, definitions) == 0x0c,
                 "RrUiSpriteManager.definitions");
RR_LAYOUT_ASSERT(offsetof(RrUiSpriteManager, definition_count) == 0x10,
                 "RrUiSpriteManager.definition_count");

/* Native font glyph and font table matching rr::recovered::input_font::{FontGlyph,Font}. */
typedef struct RrFontGlyph {
    uint8_t _raw[0x2c];
} RrFontGlyph;

RR_LAYOUT_ASSERT(sizeof(RrFontGlyph) == 0x2c, "RrFontGlyph size");

typedef struct RrFont {
    uint8_t _pad_00[0x14];
    float texture_height;     /* +0x14 */
    uint8_t _pad_18[0x10];
    void *begin;              /* +0x28 */
    void *end;                /* +0x2c */
    uint32_t _pad_30;         /* +0x30 */
    void *fallback;           /* +0x34 */
    RrFontGlyph line_break;   /* +0x38..+0x63 */
    uint32_t _pad_64;         /* +0x64 */
    struct RrFont *alternate; /* +0x68 */
} RrFont;

RR_LAYOUT_ASSERT(offsetof(RrFont, texture_height) == 0x14, "RrFont.texture_height");
RR_LAYOUT_ASSERT(offsetof(RrFont, begin) == 0x28, "RrFont.begin");
RR_LAYOUT_ASSERT(offsetof(RrFont, end) == 0x2c, "RrFont.end");
RR_LAYOUT_ASSERT(offsetof(RrFont, fallback) == 0x34, "RrFont.fallback");
RR_LAYOUT_ASSERT(offsetof(RrFont, line_break) == 0x38, "RrFont.line_break");
RR_LAYOUT_ASSERT(offsetof(RrFont, alternate) == 0x68, "RrFont.alternate");

/* Native elUIScreen prefix matching rr::recovered::ui::UiScreen + repeat state. */
typedef struct RrUiScreen {
    uint8_t _pad_00[0x0c];
    void *root_item;          /* +0x0c (kUiScreenRootItemOffset) */
    uint32_t _pad_10;         /* +0x10 */
    void *focused_item;       /* +0x14 (kUiScreenFocusedItemOffset) */
    uint8_t _pad_18[0x10];    /* +0x18..+0x27 */
    uint32_t input_mask;      /* +0x28 */
    int32_t repeat_dir;       /* +0x2c */
    int32_t repeat_countdown; /* +0x30 */
    int32_t repeat_item_id;   /* +0x34 */
} RrUiScreen;

RR_LAYOUT_ASSERT(offsetof(RrUiScreen, root_item) == 0x0c, "RrUiScreen.root_item");
RR_LAYOUT_ASSERT(offsetof(RrUiScreen, focused_item) == 0x14, "RrUiScreen.focused_item");
RR_LAYOUT_ASSERT(offsetof(RrUiScreen, input_mask) == 0x28, "RrUiScreen.input_mask");
RR_LAYOUT_ASSERT(offsetof(RrUiScreen, repeat_dir) == 0x2c, "RrUiScreen.repeat_dir");
RR_LAYOUT_ASSERT(offsetof(RrUiScreen, repeat_countdown) == 0x30, "RrUiScreen.repeat_countdown");
RR_LAYOUT_ASSERT(offsetof(RrUiScreen, repeat_item_id) == 0x34, "RrUiScreen.repeat_item_id");

/* Native gaMenu prefix used by UI menu helpers. */
typedef struct RrUiMenu {
    void **vtable;          /* +0x00 */
    uint8_t _pad_04[0x28];  /* +0x04..+0x2b */
    int32_t focus_id;       /* +0x2c */
    uint8_t _pad_30[0x88];  /* +0x30..+0xb7 */
    RrUiScreen *screen;     /* +0xb8 */
} RrUiMenu;

RR_LAYOUT_ASSERT(offsetof(RrUiMenu, focus_id) == 0x2c, "RrUiMenu.focus_id");
RR_LAYOUT_ASSERT(offsetof(RrUiMenu, screen) == 0xb8, "RrUiMenu.screen");

/* Graphics backend state matching rr::recovered::render::ApplicationFrameState & PresentParameters56. */
typedef struct RrGraphicsBackend {
    uint8_t _pad_000[0x78];
    void *d3d_device; /* +0x78 (ApplicationFrameState.device_78) */
    uint8_t _pad_07c[0x170];
    uint32_t presentation_interval; /* +0x1ec */
    uint8_t _pad_1f0[0x60];
    uint32_t multisample_count;     /* +0x250 */
    uint8_t _pad_254[0x234];
    uint32_t active_buffer_index;   /* +0x488 */
    uint8_t _pad_48c[0x28];
    float frame_interval_ms;        /* +0x4b4 */
    uint8_t _pad_4b8[0x08];
    uint32_t last_frame_qpc_lo;     /* +0x4c0 */
    uint32_t frame_counter;         /* +0x4c4 */
    uint32_t frame_ticks;           /* +0x4c8 */
    float elapsed_time;             /* +0x4cc */
    uint32_t frame_steps[2];        /* +0x4d0..+0x4d7 */
    uint32_t last_frame_steps;      /* +0x4d8 */
    uint8_t _pad_4dc[0x6b4];
    float last_frame_ms;            /* +0xb90 */
} RrGraphicsBackend;

RR_LAYOUT_ASSERT(offsetof(RrGraphicsBackend, d3d_device) == 0x78, "RrGraphicsBackend.d3d_device");
RR_LAYOUT_ASSERT(offsetof(RrGraphicsBackend, presentation_interval) == 0x1ec, "RrGraphicsBackend.presentation_interval");
RR_LAYOUT_ASSERT(offsetof(RrGraphicsBackend, multisample_count) == 0x250, "RrGraphicsBackend.multisample_count");
RR_LAYOUT_ASSERT(offsetof(RrGraphicsBackend, active_buffer_index) == 0x488, "RrGraphicsBackend.active_buffer_index");
RR_LAYOUT_ASSERT(offsetof(RrGraphicsBackend, frame_interval_ms) == 0x4b4, "RrGraphicsBackend.frame_interval_ms");
RR_LAYOUT_ASSERT(offsetof(RrGraphicsBackend, last_frame_qpc_lo) == 0x4c0, "RrGraphicsBackend.last_frame_qpc_lo");
RR_LAYOUT_ASSERT(offsetof(RrGraphicsBackend, frame_ticks) == 0x4c8, "RrGraphicsBackend.frame_ticks");
RR_LAYOUT_ASSERT(offsetof(RrGraphicsBackend, elapsed_time) == 0x4cc, "RrGraphicsBackend.elapsed_time");
RR_LAYOUT_ASSERT(offsetof(RrGraphicsBackend, frame_steps) == 0x4d0, "RrGraphicsBackend.frame_steps");
RR_LAYOUT_ASSERT(offsetof(RrGraphicsBackend, last_frame_steps) == 0x4d8, "RrGraphicsBackend.last_frame_steps");
RR_LAYOUT_ASSERT(offsetof(RrGraphicsBackend, last_frame_ms) == 0xb90, "RrGraphicsBackend.last_frame_ms");

typedef struct RrGraphicsDevice {
    uint8_t _pad_000[0x28];
    uint32_t frame_number;   /* +0x28 */
    float fps;               /* +0x2c */
    uint8_t _pad_030[0x2ca0];
    uint32_t active_slot;    /* +0x2cd0 */
} RrGraphicsDevice;

RR_LAYOUT_ASSERT(offsetof(RrGraphicsDevice, frame_number) == 0x28, "RrGraphicsDevice.frame_number");
RR_LAYOUT_ASSERT(offsetof(RrGraphicsDevice, fps) == 0x2c, "RrGraphicsDevice.fps");
RR_LAYOUT_ASSERT(offsetof(RrGraphicsDevice, active_slot) == 0x2cd0, "RrGraphicsDevice.active_slot");

typedef struct RrResetRequest {
    uint8_t _pad_00[0x18];
    uint32_t multisample_count; /* +0x18 */
} RrResetRequest;

RR_LAYOUT_ASSERT(offsetof(RrResetRequest, multisample_count) == 0x18, "RrResetRequest.multisample_count");

/* DecodeWorkerThread layout matching rr::recovered::decode_worker::DecodeWorkerThread (0x24c bytes). */
typedef struct RrDecodeWorkerThread {
    void *vtable;              /* +0x00 */
    uint32_t priority;         /* +0x04 */
    void *thread_handle;       /* +0x08 */
    uint32_t thread_id;        /* +0x0c */
    uint8_t unknown_10;        /* +0x10 */
    uint8_t _pad_11[3];        /* +0x11..+0x13 */
    void *request_event;       /* +0x14 */
    void *idle_event;          /* +0x18 */
    uint8_t stop;              /* +0x1c */
    uint8_t _pad_1d[3];        /* +0x1d..+0x1f */
    RrInlineNarrowText path;   /* +0x20..+0x37 */
    uint32_t target_rate;      /* +0x38 */
    float *out_samples;        /* +0x3c */
    int32_t out_count;         /* +0x40 */
    uint8_t *input_buf;        /* +0x44 */
    uint32_t input_size;       /* +0x48 */
    char title[256];           /* +0x4c..+0x14b */
    char artist[256];          /* +0x14c..+0x24b */
} RrDecodeWorkerThread;

RR_LAYOUT_ASSERT(offsetof(RrDecodeWorkerThread, priority) == 0x04, "RrDecodeWorkerThread.priority");
RR_LAYOUT_ASSERT(offsetof(RrDecodeWorkerThread, thread_handle) == 0x08, "RrDecodeWorkerThread.thread_handle");
RR_LAYOUT_ASSERT(offsetof(RrDecodeWorkerThread, thread_id) == 0x0c, "RrDecodeWorkerThread.thread_id");
RR_LAYOUT_ASSERT(offsetof(RrDecodeWorkerThread, request_event) == 0x14, "RrDecodeWorkerThread.request_event");
RR_LAYOUT_ASSERT(offsetof(RrDecodeWorkerThread, idle_event) == 0x18, "RrDecodeWorkerThread.idle_event");
RR_LAYOUT_ASSERT(offsetof(RrDecodeWorkerThread, stop) == 0x1c, "RrDecodeWorkerThread.stop");
RR_LAYOUT_ASSERT(offsetof(RrDecodeWorkerThread, path) == 0x20, "RrDecodeWorkerThread.path");
RR_LAYOUT_ASSERT(offsetof(RrDecodeWorkerThread, target_rate) == 0x38, "RrDecodeWorkerThread.target_rate");
RR_LAYOUT_ASSERT(offsetof(RrDecodeWorkerThread, out_samples) == 0x3c, "RrDecodeWorkerThread.out_samples");
RR_LAYOUT_ASSERT(offsetof(RrDecodeWorkerThread, out_count) == 0x40, "RrDecodeWorkerThread.out_count");
RR_LAYOUT_ASSERT(offsetof(RrDecodeWorkerThread, input_buf) == 0x44, "RrDecodeWorkerThread.input_buf");
RR_LAYOUT_ASSERT(offsetof(RrDecodeWorkerThread, input_size) == 0x48, "RrDecodeWorkerThread.input_size");
RR_LAYOUT_ASSERT(offsetof(RrDecodeWorkerThread, title) == 0x4c, "RrDecodeWorkerThread.title");
RR_LAYOUT_ASSERT(offsetof(RrDecodeWorkerThread, artist) == 0x14c, "RrDecodeWorkerThread.artist");
RR_LAYOUT_ASSERT(sizeof(RrDecodeWorkerThread) == 0x24c, "RrDecodeWorkerThread size");

/* Game.exe wsAudioDecoder base vtable layout (VA 0x00a008a4). */
typedef struct RrAudioDecoderVtbl {
    void *(__thiscall *scalar_dtor)(void *self, uint8_t flags);
    uint8_t(__thiscall *open)(void *self, const void *wide_path, uint8_t loop);
    void(__thiscall *close)(void *self);
    uint8_t(__thiscall *has_error)(void *self);
    void(__thiscall *slot_10)(void *self);
    uint32_t(__thiscall *get_sample_rate)(void *self);
    uint32_t(__thiscall *get_channels)(void *self);
    uint64_t(__thiscall *get_total_samples)(void *self);
    int32_t(__thiscall *read_pcm)(void *self, void *dst, uint32_t bytes, uint8_t loop);
    void(__thiscall *seek_seconds)(void *self, float seconds);
} RrAudioDecoderVtbl;

RR_LAYOUT_ASSERT(sizeof(RrAudioDecoderVtbl) == 40, "RrAudioDecoderVtbl size");

/* Scene elVisual / elVisual3d / elVisualCustom prefix. */
typedef struct RrSceneVisual {
    uint8_t _pad_00[0x14];
    uint8_t visible;      /* +0x14 (20) */
    uint8_t _pad_15[0x0f];
    uint32_t model_token; /* +0x24 (36) */
    union {
        float matrix[12]; /* +0x28..+0x57 (3x4 transform) */
        struct {
            float basis[9];    /* +0x28 (40) */
            float position[3]; /* +0x4c (76) */
        };
    };
    uint8_t _pad_58[0x28];
    uint32_t render_mask; /* +0x80 (128) */
    uint8_t _pad_84[0x05];
    uint8_t cull_flags;   /* +0x89 (137) */
} RrSceneVisual;

RR_LAYOUT_ASSERT(offsetof(RrSceneVisual, visible) == 0x14, "RrSceneVisual.visible");
RR_LAYOUT_ASSERT(offsetof(RrSceneVisual, model_token) == 0x24, "RrSceneVisual.model_token");
RR_LAYOUT_ASSERT(offsetof(RrSceneVisual, matrix) == 0x28, "RrSceneVisual.matrix");
RR_LAYOUT_ASSERT(offsetof(RrSceneVisual, position) == 0x4c, "RrSceneVisual.position");
RR_LAYOUT_ASSERT(offsetof(RrSceneVisual, render_mask) == 0x80, "RrSceneVisual.render_mask");
RR_LAYOUT_ASSERT(offsetof(RrSceneVisual, cull_flags) == 0x89, "RrSceneVisual.cull_flags");

/* Player track progress tracker. */
typedef struct RrTrackTracker {
    uint8_t _pad_00[0x74];
    float track_length; /* +0x74 (116) */
    float distance;     /* +0x78 (120) */
} RrTrackTracker;

RR_LAYOUT_ASSERT(offsetof(RrTrackTracker, track_length) == 0x74, "RrTrackTracker.track_length");
RR_LAYOUT_ASSERT(offsetof(RrTrackTracker, distance) == 0x78, "RrTrackTracker.distance");

/* gaRaceManager singleton prefix. */
typedef struct RrRaceManager {
    uint8_t _pad_00[0x04];
    void *pace_marker; /* +0x04 */
    uint8_t _pad_08[0x04];
    uint8_t paused;    /* +0x0c (12) */
} RrRaceManager;

RR_LAYOUT_ASSERT(offsetof(RrRaceManager, pace_marker) == 0x04, "RrRaceManager.pace_marker");
RR_LAYOUT_ASSERT(offsetof(RrRaceManager, paused) == 0x0c, "RrRaceManager.paused");

/* gaCameraSet layout used by race_camera.h and race_culling_signs.h. */
typedef struct RrCameraSet {
    uint8_t _pad_00[0x04];
    void *player;               /* +0x04 */
    void *viewport;             /* +0x08 */
    void **cameras_begin;       /* +0x0c */
    void **cameras_end;         /* +0x10 */
    uint8_t _pad_14[0x18];
    int32_t active_mode;        /* +0x2c (44) */
    uint8_t _pad_30[0x20];
    uint8_t auto_switch;        /* +0x50 (80) */
    uint8_t _pad_51[0x13];
    int32_t pending_mode;       /* +0x64 (100) */
    uint8_t _pad_68[0x04];
    int32_t pending_transition; /* +0x6c (108) */
} RrCameraSet;

RR_LAYOUT_ASSERT(offsetof(RrCameraSet, player) == 0x04, "RrCameraSet.player");
RR_LAYOUT_ASSERT(offsetof(RrCameraSet, viewport) == 0x08, "RrCameraSet.viewport");
RR_LAYOUT_ASSERT(offsetof(RrCameraSet, cameras_begin) == 0x0c, "RrCameraSet.cameras_begin");
RR_LAYOUT_ASSERT(offsetof(RrCameraSet, cameras_end) == 0x10, "RrCameraSet.cameras_end");
RR_LAYOUT_ASSERT(offsetof(RrCameraSet, active_mode) == 0x2c, "RrCameraSet.active_mode");
RR_LAYOUT_ASSERT(offsetof(RrCameraSet, auto_switch) == 0x50, "RrCameraSet.auto_switch");
RR_LAYOUT_ASSERT(offsetof(RrCameraSet, pending_mode) == 0x64, "RrCameraSet.pending_mode");
RR_LAYOUT_ASSERT(offsetof(RrCameraSet, pending_transition) == 0x6c,
                 "RrCameraSet.pending_transition");

/* gaCameraBase / gaCameraChase / gaCameraOrbit fields used by race_camera.h. */
typedef struct RrGameCamera {
    uint8_t _pad_00[0x08];
    int32_t mode;          /* +0x08 */
    uint8_t active;        /* +0x0c (12) */
    uint8_t _pad_0d[0x03];
    float weight;          /* +0x10 (16) */
    float blend;           /* +0x14 (20) */
    uint8_t _pad_18[0x18];
    float fov;             /* +0x30 (48) */
    uint8_t _pad_34[0x04];
    float transform[12];   /* +0x38 (56) */
    uint8_t _pad_68[0x60];
    float look_target[3];  /* +0xc8 (200) */
    float orbit_pitch;     /* +0xd4 (212) */
    float orbit_distance;  /* +0xd8 (216) */
    float orbit_yaw;       /* +0xdc (220) */
} RrGameCamera;

RR_LAYOUT_ASSERT(offsetof(RrGameCamera, mode) == 0x08, "RrGameCamera.mode");
RR_LAYOUT_ASSERT(offsetof(RrGameCamera, active) == 0x0c, "RrGameCamera.active");
RR_LAYOUT_ASSERT(offsetof(RrGameCamera, weight) == 0x10, "RrGameCamera.weight");
RR_LAYOUT_ASSERT(offsetof(RrGameCamera, blend) == 0x14, "RrGameCamera.blend");
RR_LAYOUT_ASSERT(offsetof(RrGameCamera, fov) == 0x30, "RrGameCamera.fov");
RR_LAYOUT_ASSERT(offsetof(RrGameCamera, transform) == 0x38, "RrGameCamera.transform");
RR_LAYOUT_ASSERT(offsetof(RrGameCamera, look_target) == 0xc8, "RrGameCamera.look_target");
RR_LAYOUT_ASSERT(offsetof(RrGameCamera, orbit_pitch) == 0xd4, "RrGameCamera.orbit_pitch");
RR_LAYOUT_ASSERT(offsetof(RrGameCamera, orbit_distance) == 0xd8, "RrGameCamera.orbit_distance");
RR_LAYOUT_ASSERT(offsetof(RrGameCamera, orbit_yaw) == 0xdc, "RrGameCamera.orbit_yaw");

/* Final elCamera view/projection fields. */
typedef struct RrRenderCamera {
    uint8_t _pad_00[0x0c];
    float far_clip;         /* +0x0c (12) */
    uint8_t _pad_10[0x20];
    float fov;              /* +0x30 (48) */
    uint8_t _pad_34[0x10];
    float view_matrix[12];  /* +0x44 (68) */
} RrRenderCamera;

RR_LAYOUT_ASSERT(offsetof(RrRenderCamera, far_clip) == 0x0c, "RrRenderCamera.far_clip");
RR_LAYOUT_ASSERT(offsetof(RrRenderCamera, fov) == 0x30, "RrRenderCamera.fov");
RR_LAYOUT_ASSERT(offsetof(RrRenderCamera, view_matrix) == 0x44, "RrRenderCamera.view_matrix");

/* gaAudioManager music-pause fields used by photo mode. */
typedef struct RrAudioManager {
    uint8_t _pad_00[0x64];
    void *music_source;   /* +0x64 (100) */
    uint8_t _pad_68[0x05];
    uint8_t music_paused; /* +0x6d (109) */
} RrAudioManager;

RR_LAYOUT_ASSERT(offsetof(RrAudioManager, music_source) == 0x64, "RrAudioManager.music_source");
RR_LAYOUT_ASSERT(offsetof(RrAudioManager, music_paused) == 0x6d, "RrAudioManager.music_paused");

#endif /* RERIFF_GAME_LAYOUTS_H */
