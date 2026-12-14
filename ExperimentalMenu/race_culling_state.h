/* Part of race_culling.h: shared culling state, constants, exports and custom-mesh toggle. */
/* Optional track culling disable.
 *
 * The race manager keeps every gaTriggerCullingVolume that was created from
 * the track. Each volume owns the props/triggers for a section and the game
 * hides the whole section when its per-view visibility counters reach zero.
 * Writing the counters non-zero keeps those sections eligible on the next
 * tick. While the race is paused the trigger manager does not tick, so the
 * paused path also forces the volume's existing onVisible callbacks.
 *
 * Opt-in: [graphics] disable_culling=1 in client.ini. Restart to apply.
 */
typedef void(__thiscall *RaceCullingVisible)(void *, int, BYTE);
typedef void(__cdecl *RaceCullingVisualVisible)(void *, BYTE);
typedef void(__cdecl *RaceCullingTrackTick)(void *, float *);
typedef void(__cdecl *RaceCullingStripTick)(void *, BYTE, BYTE, float, void *);
typedef void *(__cdecl *RaceCullingBackNode)(void *, void **, float *);

static BOOL race_culling_enabled, race_culling_trace, race_culling_trace_announced,
    race_culling_visual_announced;
static unsigned race_culling_frames, race_culling_volume_count, race_culling_valid_count,
    race_culling_forced_count, race_culling_prop_count, race_culling_prop_forced;
static unsigned race_culling_ramp_count, race_culling_ramp_forced, race_culling_cuboid_count,
    race_culling_segment_count;
static unsigned race_culling_strip_count, race_culling_strip_block_count, race_culling_strip_forced;
static unsigned race_culling_block_unique, race_culling_block_duplicate;
static unsigned race_building_strips, race_building_blocks, race_building_visible;
static BOOL race_retain_buildings;
static float race_culling_block_min, race_culling_block_max;
static BOOL race_culling_pool_expanded;
static BOOL race_track_pool_relocated;
static BYTE *race_track_pool_base;
static int race_retention_tier;
static int race_retention_pool;
static int race_retention_block_cap;
static int race_window_behind, race_window_ahead;
static float race_player_distance;
/* Tier retention is expressed in strip blocks. Convert the block window to
 * world units once per track so props, prop nodes and ramps use the same
 * behind limit as the retained road/wall strips. */
static float race_culling_block_distance = 4.0f;
static float race_culling_release_window;
static BOOL race_culling_widen_behind(BYTE *base, double behind);
static BOOL race_prop_gate_active;
static float race_prop_gate_behind, race_prop_gate_ahead, race_prop_gate_pos[3],
    race_prop_gate_fwd[3];
static int race_track_block_total;
static void *race_culling_prewarm_done;
static void *race_culling_prewarm_road;
static float race_culling_prewarm_track_len;
static RaceCullingVisible race_culling_force_visible, race_culling_on_visible;
static RaceCullingVisualVisible race_culling_visual;
typedef void(__cdecl *RaceCullingContextDirty)(void *);
static RaceCullingContextDirty race_culling_context_dirty;
static RaceCullingTrackTick race_culling_track_tick;
static RaceCullingStripTick race_culling_strip_tick;
static RaceCullingBackNode race_culling_back_node;
typedef void *(__cdecl *RaceCullingStripCtor)(void *, int);
typedef void(__thiscall *RaceCullingSetCollision)(void *, BYTE);
typedef BYTE(__thiscall *RaceModelExtents)(void *, void *, float *, float *, BYTE);
#define RACE_MODEL_EXTENT_CACHE_MAX 128
typedef struct {
    DWORD token;
    BOOL valid;
    float size[3], center[3];
} RaceModelExtentEntry;
static RaceModelExtentEntry race_model_extents[RACE_MODEL_EXTENT_CACHE_MAX];
static unsigned race_model_extent_count;
static BOOL race_model_extents_announced;
typedef void *(__cdecl *RaceCullingOperatorNew)(size_t);
typedef void(__cdecl *RaceCullingOperatorDelete)(void *);
/* The capture buffer must hold the whole track: the road mesh wraps at the
 * capacity, so a short buffer overwrites the start with the end of the track.
 * 131072 vertices covers ~14500 blocks; the pre-race window is reused. */
#define RACE_CAPTURE_VERTEX_CAP 131072u
#define RACE_ROAD_CHUNK_MAX 256
#define RACE_ROAD_CHUNK_VERTS 512u
#define RACE_ROAD_CHUNK_OVERLAP 32u
#define RACE_ROAD_CHUNK_STRIDE (RACE_ROAD_CHUNK_VERTS - RACE_ROAD_CHUNK_OVERLAP)
#define RACE_ROAD_CHUNK_SAMPLES 8
/* Road samples used by the occluder test. The road is about 12 m wide, so a
 * point within this half-width (plus the object's radius) is on the track. */
#define RACE_TRACK_HALF_WIDTH 6.0f
#define RACE_TRACK_POINT_MAX 160
#define RACE_CHUNK_PROTECT_BEHIND 24
#define RACE_CHUNK_PROTECT_AHEAD 48
#define RACE_CHUNK_SEAM_GAP 24
#define RACE_CHUNK_CROSS_RADIUS 5.0f
#define RACE_CHUNK_CROSS_VERTICAL 8.0f
typedef struct {
    BYTE *strip;
    int start_block, end_block;
    float lo[3], hi[3];
    float samples[RACE_ROAD_CHUNK_SAMPLES][3];
    unsigned sample_count;
} RaceRoadChunk;
static RaceCullingStripCtor race_culling_strip_ctor;
static RaceCullingSetCollision race_culling_set_collision;
static RaceCullingOperatorNew race_culling_operator_new;
static RaceCullingOperatorDelete race_culling_operator_delete;
static BYTE *race_capture_vertices;
static unsigned race_capture_vertex_capacity;
static RaceRoadChunk race_culling_road_chunks[RACE_ROAD_CHUNK_MAX];
static unsigned race_culling_road_chunk_count;
/* Occluder pass: hide scenery/buildings and foreign progress that cross the
 * corridor of the road the car is actually on. */
static BOOL race_hide_occluders, race_hide_foreign_road;
static BOOL race_occluder_pose_valid;
static float race_occluder_pos[3], race_occluder_fwd[3];
static int race_occluder_block;
static unsigned race_occluder_buildings, race_occluder_blocks, race_occluder_chunks,
    race_occluder_diag_count;
static float race_occluder_track[RACE_TRACK_POINT_MAX][3];
static int race_occluder_track_block[RACE_TRACK_POINT_MAX];
static unsigned race_occluder_track_count;
static BOOL race_occluder_camera_valid;
static float race_occluder_camera_pos[3], race_occluder_camera_right[3],
    race_occluder_camera_fwd[3];
static float race_occluder_camera_fov = 70.0f, race_screen_aspect = 16.0f / 9.0f;
#define RACE_OCCLUDER_HOLD_MAX 256
#define RACE_OCCLUDER_HOLD_FRAMES 45
static void *race_occluder_held_visual[RACE_OCCLUDER_HOLD_MAX];
static unsigned race_occluder_held_until[RACE_OCCLUDER_HOLD_MAX];
static unsigned race_occluder_held_count;
static BOOL race_culling_player_pose(BYTE *base, float *pos, float *fwd);
static float race_culling_player_distance(BYTE *base);
static BOOL race_occluder_sample_valid(const float *p);
/* Side type-6 strips reuse the original sign tick at a shifted pace time.
 * Each one adds a forward window of scrolling base/glow signs without
 * touching the original strip's +268/+300 arrays or its destructor. */
static void *race_sign_strips[4];
static int race_sign_strip_count;
static void *race_sign_manager;
static BOOL race_sign_announced;
static inline void race_visual_unclip(void *visual) {
    RrSceneVisual *v = (RrSceneVisual *)visual;
    v->render_mask = 0x0FFF;
    v->cull_flags &= (uint8_t)~1U;
}
static inline void race_visual_show(void *visual) {
    ((RrSceneVisual *)visual)->visible = 1;
    race_visual_unclip(visual);
}
static inline void race_visual_hide(void *visual) {
    RrSceneVisual *v = (RrSceneVisual *)visual;
    v->visible = 0;
    v->render_mask = 0;
}
__declspec(dllexport) int __cdecl ReRiffConfigureCullingVisible(void *callback) {
    if (!callback)
        return 0;
    race_culling_visual = (RaceCullingVisualVisible)callback;
    return 1;
}
__declspec(dllexport) int __cdecl ReRiffConfigureCullingTrackTick(void *callback) {
    if (!callback)
        return 0;
    race_culling_track_tick = (RaceCullingTrackTick)callback;
    return 1;
}
__declspec(dllexport) int __cdecl ReRiffConfigureCullingStripTick(void *callback) {
    if (!callback)
        return 0;
    race_culling_strip_tick = (RaceCullingStripTick)callback;
    return 1;
}
__declspec(dllexport) int __cdecl ReRiffConfigureCullingBackNode(void *callback) {
    if (!callback)
        return 0;
    race_culling_back_node = (RaceCullingBackNode)callback;
    return 1;
}
__declspec(dllexport) int __cdecl ReRiffConfigureCullingStripCtor(void *callback) {
    if (!callback)
        return 0;
    race_culling_strip_ctor = (RaceCullingStripCtor)callback;
    return 1;
}
static void race_culling_force_custom(BYTE *strip, BOOL visible) {
    BYTE *custom = *(BYTE **)(strip + 256);
    if (!custom || !readable(custom, 180))
        return;
    RrSceneVisual *cv = (RrSceneVisual *)custom;
    cv->visible = visible ? 1 : 0;
    if (!visible) {
        /* Hiding only the custom mesh left its rail/sign visuals visible, so a
         * "culled" crossing loop still appeared as a ring of neon rails. */
        for (int off = 268; off <= 300; off += 32) {
            for (int i = 0; i < 8; i++) {
                void **slot = (void **)(strip + off + i * 4);
                if (!readable(slot, 4))
                    continue;
                void *rail = *slot;
                if (!rail || !readable(rail, 132))
                    continue;
                ((RrSceneVisual *)rail)->visible = 0;
                if (race_culling_visual)
                    race_culling_visual(rail, 0);
            }
        }
        return;
    }
    race_visual_unclip(custom);
    BYTE *shader = *(BYTE **)(custom + 152);
    if (shader && readable(shader, 1592)) {
        *((float *)(shader + 1576)) = 0.0f;
        *((float *)(shader + 1580)) = 100000.0f;
        *((float *)(shader + 1584)) = 0.0f;
        *((float *)(shader + 1588)) = 100000.0f;
    }
    /* The road rails/signs are the elSSP<elVisual3d> arrays at +268 and +300. */
    for (int off = 268; off <= 300; off += 32) {
        for (int i = 0; i < 8; i++) {
            void **slot = (void **)(strip + off + i * 4);
            if (!readable(slot, 4))
                continue;
            void *rail = *slot;
            if (!rail || !readable(rail, 132))
                continue;
            RrSceneVisual *rv = (RrSceneVisual *)rail;
            BOOL was_hidden = rv->visible == 0;
            rv->visible = visible ? 1 : 0;
            if (!visible)
                continue;
            race_visual_unclip(rail);
            if (was_hidden && race_culling_visual)
                race_culling_visual(rail, 1);
        }
    }
}
