/* Part of race_culling.h: track strip pool relocation, retention patches and
 * install_race_culling(). */
#include "gaTrackStrip_ctor_blob.h"

/* The constructor's own 64-slot pool is far too small for the photo-mode
 * prewarm. Relocate its IL to a copy whose three ldc.i4.s 64 sites use the
 * tier-sized pool, then point the MethodDef RVA at the copy. The original body
 * stays in place, expanded to 127 slots, as a fallback for any path that
 * already compiled it or if the copy cannot be installed safely.
 *
 * A method RVA must stay inside the mapped PE image, and the rewritten body is
 * 10760 bytes, so it fits no inter-section gap. The zero tail of .data looked
 * free, but the game's static objects and arenas reuse it; the JIT then read
 * an overwritten header and track load failed with BadImageFormatException
 * "Invalid method header format 1". Place the copy in .reloc instead: the
 * loader consumes the base relocation records before this runs, no runtime
 * code reads them again, and the section lies inside both SizeOfRawData and
 * VirtualSize for every PE reader. */
static BYTE *race_track_ctor_image_slot(BYTE *base) {
    /* .reloc spans RVA 0x854000..0x885000. Stay clear of its first page so
     * the choice does not depend on the blob size. */
    static const DWORD rva = 0x855000;
    BYTE *memory = base + rva;
    return readable(memory, RERIFF_TRACK_CTOR_BLOB_SIZE) ? memory : NULL;
}
static BOOL race_track_pool_install(BYTE *base, int pool) {
    static BOOL attempted, installed;
    if (attempted)
        return installed;
    attempted = TRUE;
    if (!readable(base + RERIFF_TRACK_CTOR_RVA_FIELD, 4)) {
        log_line("Track ctor relocation: MethodDef RVA is not readable.");
        return FALSE;
    }
    DWORD *slot = (DWORD *)(base + RERIFF_TRACK_CTOR_RVA_FIELD);
    if (*slot != 0x271e78) {
        char line[160];
        snprintf(line, sizeof(line), "Track ctor relocation skipped: MethodDef RVA is %08X.",
                 (unsigned)*slot);
        log_line(line);
        return FALSE;
    }
    BYTE *memory = race_track_ctor_image_slot(base);
    if (!memory) {
        log_line(
            "Track ctor relocation: .reloc image range is unavailable; keeping the 127-slot body.");
        return FALSE;
    }
    char range[128];
    snprintf(range, sizeof(range), "Track ctor .reloc range=%08X.",
             (unsigned)((BYTE *)memory - base));
    log_line(range);
    DWORD old, ignored;
    if (!VirtualProtect(memory, RERIFF_TRACK_CTOR_BLOB_SIZE, PAGE_READWRITE, &old)) {
        log_line("Track ctor relocation: in-image body range is not writable.");
        return FALSE;
    }
    static BYTE body[RERIFF_TRACK_CTOR_BLOB_SIZE];
    memcpy(body, race_track_ctor_blob, sizeof(body));
    /* Give the type-2/3 wall custom mesh room for the whole driven edge. */
    for (unsigned i = 0; i + 5 <= sizeof(body); i++) {
        if (body[i] == 0x20 && body[i + 1] == 0x58 && body[i + 2] == 0x06 && body[i + 3] == 0x00 &&
            body[i + 4] == 0x00) {
            *(int *)(body + i + 1) = 65536;
            break;
        }
    }
    if (pool != 512) {
        int replaced = 0;
        for (unsigned i = 0; i + 5 <= sizeof(body); i++) {
            if (body[i] == 0x20 && body[i + 1] == 0x00 && body[i + 2] == 0x02 &&
                body[i + 3] == 0x00 && body[i + 4] == 0x00) {
                *(int *)(body + i + 1) = pool;
                replaced++;
                break;
            }
        }
        if (replaced != 1)
            log_line("Track ctor pool patch: expected one 512 immediate; using the blob value.");
    }
    memcpy(memory, body, sizeof(body));
    VirtualProtect(memory, RERIFF_TRACK_CTOR_BLOB_SIZE, old, &ignored);
    /* The CLR reads this header at first JIT. Refuse to redirect the MethodDef
     * if the copy did not survive the write; the 127-slot original remains. */
    if (memcmp(memory, body, sizeof(body)) || (memory[0] & 3) != 3) {
        log_line("Track ctor relocation: .reloc body did not verify; keeping the 127-slot body.");
        return FALSE;
    }
    DWORD rva = (DWORD)(memory - base);
    if (!VirtualProtect(slot, 4, PAGE_READWRITE, &old)) {
        log_line("Track ctor relocation: metadata page is not writable.");
        return FALSE;
    }
    *slot = rva;
    VirtualProtect(slot, 4, old, &ignored);
    FlushInstructionCache(GetCurrentProcess(), memory, RERIFF_TRACK_CTOR_BLOB_SIZE);
    char readback[128];
    snprintf(readback, sizeof(readback), "Track ctor RVA readback=%08X.", (unsigned)*slot);
    log_line(readback);
    char line[192];
    snprintf(
        line, sizeof(line),
        "Track ctor relocated: RVA %08X -> %08X, large pool=%d, small pool=127, blob=%u bytes.",
        0x271e78u, (unsigned)rva, pool, (unsigned)RERIFF_TRACK_CTOR_BLOB_SIZE);
    log_line(line);
    installed = TRUE;
    race_track_pool_base = base;
    race_track_pool_relocated = TRUE;
    return TRUE;
}

/* Managed startup calls these to have the runtime parse the relocated header
 * before a race exists. If it rejects the copy, restore the original RVA and
 * leave the 127-slot in-place body as the fallback instead of crashing at song
 * load. */
__declspec(dllexport) int __cdecl ReRiffTrackPoolRelocated(void) {
    return race_track_pool_relocated ? 1 : 0;
}
__declspec(dllexport) unsigned __cdecl ReRiffTrackPoolRva(void) {
    BYTE *base = race_track_pool_base ? race_track_pool_base : (BYTE *)GetModuleHandleW(NULL);
    if (!readable(base + RERIFF_TRACK_CTOR_RVA_FIELD, 4))
        return 0;
    return *(unsigned *)(base + RERIFF_TRACK_CTOR_RVA_FIELD);
}
__declspec(dllexport) void __cdecl ReRiffTrackPoolValidated(void) {
    if (race_track_pool_relocated)
        log_line("Track ctor relocation validated.");
}
__declspec(dllexport) int __cdecl ReRiffTrackPoolRestore(void) {
    BYTE *base = race_track_pool_base ? race_track_pool_base : (BYTE *)GetModuleHandleW(NULL);
    DWORD *slot = (DWORD *)(base + RERIFF_TRACK_CTOR_RVA_FIELD);
    DWORD old, ignored;
    if (!race_track_pool_relocated || !readable(slot, 4))
        return 0;
    if (!VirtualProtect(slot, 4, PAGE_READWRITE, &old))
        return 0;
    *slot = 0x271e78;
    VirtualProtect(slot, 4, old, &ignored);
    race_track_pool_relocated = FALSE;
    log_line("Track ctor relocation reverted to the 127-slot in-place body.");
    return 1;
}

/* gaTrackStrip.{ctor} creates three 64-entry pools: the elVisual3d vector at
 * +164, blockPoolFlags at +176, and the initialization loop bound. Raise the
 * three ldc.i4.s 64 sites to 127 before the first track load. The constructor
 * then allocates distinct visuals for the whole track instead of recycling
 * the 64-slot pool. */
static BOOL race_culling_expand_pool(BYTE *base) {
    static const DWORD sites[] = {0x2731c4, 0x2731cd, 0x273a7a};
    BYTE *addresses[3];
    for (int i = 0; i < 3; i++) {
        addresses[i] = base + sites[i];
        if (!readable(addresses[i], 2) || addresses[i][0] != 0x1f || addresses[i][1] != 0x40)
            return FALSE;
    }
    DWORD old, ignored;
    if (!VirtualProtect(addresses[0], sites[2] - sites[0] + 2, PAGE_READWRITE, &old))
        return FALSE;
    for (int i = 0; i < 3; i++)
        addresses[i][1] = 0x7f;
    VirtualProtect(addresses[0], sites[2] - sites[0] + 2, old, &ignored);
    return TRUE;
}

/* tickBlocks retires the oldest block through the branch at IL_01e7. Turn
 * that beq into an unconditional br so blocks accumulate for photo mode;
 * the post-tick visual pass keeps their visuals visible. Applied before the
 * first race tick so the CLR has not compiled this method yet. */
static BOOL race_culling_retain_blocks(BYTE *base) {
    /* tickBlocks retires blocks behind the current progress through this beq.
     * Replace the num2 load with ldc.i4.m1 + nop so the compare is always
     * -1 == -1 and the erase path is skipped. Keeping beq.s (instead of a raw
     * br.s) leaves the IL evaluation stack balanced. tickSpecialBlocks is left
     * vanilla so destructible special blocks (the barriers across the track)
     * still retire after they are hit. */
    BYTE *site = base + 0x26c624;
    static const BYTE expected[] = {0x11, 0x08, 0x15, 0x2e, 0x33};
    if (!readable(site, sizeof(expected)) || memcmp(site, expected, sizeof(expected)))
        return FALSE;
    DWORD old, ignored;
    if (!VirtualProtect(site, sizeof(expected), PAGE_READWRITE, &old))
        return FALSE;
    site[0] = 0x15;
    site[1] = 0x00;
    VirtualProtect(site, sizeof(expected), old, &ignored);
    return TRUE;
}

/* Edge barriers are wall segments appended to the type-2/3 custom mesh.
 * spawnNewWallSegment erases the triangles behind the forward-only cursor, and
 * the ctor allocates only 1624 wall vertices, so the barrier vanishes just
 * behind the car. Enlarge the vertex pool and skip the erase: the wall then
 * accumulates over the driven track and stays visible in free look/photo. */
static BOOL race_culling_retain_walls(BYTE *base) {
    BOOL ok = FALSE;
    BYTE *pool = base + 0x27306c;
    static const BYTE pool_expected[] = {0x20, 0x58, 0x06, 0x00, 0x00};
    if (readable(pool, sizeof(pool_expected)) &&
        !memcmp(pool, pool_expected, sizeof(pool_expected))) {
        DWORD old, ignored;
        if (VirtualProtect(pool, sizeof(pool_expected), PAGE_READWRITE, &old)) {
            *(int *)(pool + 1) = 65536;
            VirtualProtect(pool, sizeof(pool_expected), old, &ignored);
            ok = TRUE;
        }
    }
    BYTE *erase = base + 0x26e93d;
    static const BYTE erase_expected[] = {0x11, 0x04, 0x2d, 0x3e};
    if (readable(erase, sizeof(erase_expected)) &&
        !memcmp(erase, erase_expected, sizeof(erase_expected))) {
        DWORD old, ignored;
        if (VirtualProtect(erase, sizeof(erase_expected), PAGE_READWRITE, &old)) {
            erase[0] = 0x2b;
            erase[1] = 0x40;
            erase[2] = 0x00;
            erase[3] = 0x00;
            VirtualProtect(erase, sizeof(erase_expected), old, &ignored);
            ok = TRUE;
        }
    }
    return ok;
}

/* Barricades and ramps use a hard-coded -30 behind window: the wall is hidden
 * and its pooled prop is released as soon as the player is 30 units past it.
 * A ramp throws the car forward, which pushes the ramp-side walls past that
 * window while they are still beside the car, so they vanish early and the
 * prop is recycled. Raise the inline -30.0 literal to the retained behind
 * window so those walls stay attached and visible. */
static BOOL race_culling_widen_behind(BYTE *base, double behind) {
    static const DWORD sites[] = {0x23afd7, 0x23c940};
    BOOL ok = FALSE;
    for (int i = 0; i < 2; i++) {
        BYTE *site = base + sites[i];
        if (!readable(site, sizeof(double)))
            continue;
        double current, value = -behind;
        memcpy(&current, site, sizeof(current));
        if (current == value) {
            ok = TRUE;
            continue;
        }
        if (!(current < 0.0))
            continue;
        DWORD old, ignored;
        if (!VirtualProtect(site, sizeof(value), PAGE_READWRITE, &old))
            continue;
        memcpy(site, &value, sizeof(value));
        VirtualProtect(site, sizeof(value), old, &ignored);
        ok = TRUE;
    }
    return ok;
}

static BOOL install_race_culling(BYTE *base) {
    WCHAR value[16];
    WCHAR client[MAX_PATH];
    wcsncpy(client, config_path, MAX_PATH - 1);
    client[MAX_PATH - 1] = 0;
    WCHAR *slash = wcsrchr(client, L'\\');
    if (slash)
        wcscpy(slash + 1, L"client.ini");
    GetPrivateProfileStringW(L"graphics", L"disable_culling", L"false", value, 16, client);
    BOOL disable_culling =
        !_wcsicmp(value, L"true") || !_wcsicmp(value, L"yes") || !wcscmp(value, L"1");
    int tier = GetPrivateProfileIntW(L"graphics", L"visual_retention", 0, client);
    if (tier < 0)
        tier = 0;
    if (tier > 10)
        tier = 10;
    race_retention_tier = tier;
    BOOL visual_retention = tier > 0;
    race_culling_enabled = disable_culling || visual_retention;
    reriff_two_sided = race_culling_enabled;
    GetPrivateProfileStringW(L"camera", L"race_orbit_trace", L"false", value, 16, client);
    race_culling_trace =
        !_wcsicmp(value, L"true") || !_wcsicmp(value, L"yes") || !wcscmp(value, L"1");
    WCHAR buildings[16], occluders[16];
    GetPrivateProfileStringW(L"graphics", L"retain_buildings", L"auto", buildings, 16, client);
    GetPrivateProfileStringW(L"graphics", L"hide_occluders", L"true", occluders, 16, client);
    race_hide_occluders =
        !_wcsicmp(occluders, L"true") || !_wcsicmp(occluders, L"yes") || !wcscmp(occluders, L"1");
    GetPrivateProfileStringW(L"graphics", L"hide_foreign_road", L"true", occluders, 16, client);
    race_hide_foreign_road =
        !_wcsicmp(occluders, L"true") || !_wcsicmp(occluders, L"yes") || !wcscmp(occluders, L"1");
    int render_width = GetPrivateProfileIntW(L"graphics", L"render_width", 0, client);
    int render_height = GetPrivateProfileIntW(L"graphics", L"render_height", 0, client);
    if (render_width > 0 && render_height > 0)
        race_screen_aspect = (float)render_width / (float)render_height;
    BOOL buildings_auto = !_wcsicmp(buildings, L"auto");
    race_retain_buildings = buildings_auto
                                ? visual_retention
                                : (!_wcsicmp(buildings, L"true") || !_wcsicmp(buildings, L"yes") ||
                                   !wcscmp(buildings, L"1"));
    if (!race_culling_enabled)
        return TRUE;
    if (!readable(base + 0x278ea0, 8) || !readable(base + 0x27959c, 8))
        return FALSE;
    race_culling_force_visible = (RaceCullingVisible)(base + 0x278ea0);
    race_culling_on_visible = (RaceCullingVisible)(base + 0x27959c);
    race_culling_context_dirty = (RaceCullingContextDirty)(base + 0x53580);
    race_culling_set_collision = (RaceCullingSetCollision)(base + 0x3bc80);
    if (readable(base + 0x52d4b4, 4))
        race_culling_operator_new = (RaceCullingOperatorNew) * (void **)(base + 0x52d4b4);
    if (readable(base + 0x52d4b0, 4))
        race_culling_operator_delete = (RaceCullingOperatorDelete) * (void **)(base + 0x52d4b0);
    BOOL expanded = race_culling_expand_pool(base);
    race_culling_pool_expanded = expanded;
    WCHAR pool_value[16];
    GetPrivateProfileStringW(L"graphics", L"track_pool_512", L"true", pool_value, 16, client);
    BOOL use_pool = visual_retention || !_wcsicmp(pool_value, L"true") ||
                    !_wcsicmp(pool_value, L"yes") || !wcscmp(pool_value, L"1");
    int pool = visual_retention ? 128 + ((tier - 1) * 896) / 9 : 512;
    race_retention_pool = pool;
    race_retention_block_cap = visual_retention ? pool : 0;
    race_window_behind = visual_retention ? pool / 2 : 0;
    race_window_ahead = visual_retention ? pool - race_window_behind : 0;
    BOOL behind =
        race_culling_widen_behind(base, race_window_behind > 60 ? race_window_behind : 120);
    BOOL relocated = use_pool ? race_track_pool_install(base, pool) : FALSE;
    BOOL retained = race_culling_retain_blocks(base);
    BOOL walls = race_culling_retain_walls(base);
    char detail[340];
    snprintf(
        detail, sizeof(detail),
        "Track visual retention tier=%d; trace=%d; block retention=%d; wall retention=%d; release "
        "window=%d; buildings=%s; occluders=%s; large pool=%d; window=%d behind + %d ahead.",
        tier, race_culling_trace ? 1 : 0, retained ? 1 : 0, walls ? 1 : 0, behind ? 1 : 0,
        race_retain_buildings ? "retained" : (buildings_auto ? "vanilla(auto)" : "vanilla"),
        race_hide_occluders ? "on" : "off", relocated ? pool : 0, race_window_behind,
        race_window_ahead);
    log_line(detail);
    return TRUE;
}
