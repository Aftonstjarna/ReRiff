/* Full decode_worker_dispatch (0x48d9c0) hook replacing flac_sample_rate.h.
 * Uses canonical RrDecodeWorkerThread layout and a pluggable extension table
 * while preserving original .mp3/.ogg/.flac/.fla decoders and Ogg resampler. */
#ifndef RERIFF_AUDIO_DECODE_DISPATCH_H
#define RERIFF_AUDIO_DECODE_DISPATCH_H

#include "game_layouts.h"
#include <limits.h>
#include <stdio.h>
#include <string.h>

typedef void *(__cdecl *AudioNewFn)(unsigned);
typedef void(__cdecl *AudioFreeFn)(void *);
typedef BYTE (*RrAudioDecodeHandlerFn)(RrDecodeWorkerThread *worker);

typedef struct RrAudioDecodeEntry {
    const char *ext; /* lowercase with leading dot, e.g. ".flac" */
    RrAudioDecodeHandlerFn decode;
} RrAudioDecodeEntry;

#define RR_AUDIO_DECODE_MAX_HANDLERS 16

static void *audio_mp3_original, *audio_ogg_original, *audio_flac_original;
static void *audio_resample_create_original, *audio_resample_process_original;
static AudioNewFn audio_new_array;
static AudioFreeFn audio_delete_array, audio_free;
static BOOL audio_dispatch_installed;
static unsigned long long flac_declared_samples;

static RrAudioDecodeEntry audio_decode_handlers[RR_AUDIO_DECODE_MAX_HANDLERS];
static int audio_decode_handler_count;

static BOOL audio_mem_readable(const void *p, size_t count) {
    if (!p || !count)
        return FALSE;
    uintptr_t addr = (uintptr_t)p;
    size_t remaining = count;
    while (remaining) {
        MEMORY_BASIC_INFORMATION mbi;
        if (!VirtualQuery((const void *)addr, &mbi, sizeof(mbi)) ||
            mbi.State != MEM_COMMIT || (mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS)))
            return FALSE;
        uintptr_t start = (uintptr_t)mbi.BaseAddress;
        uintptr_t end = start + mbi.RegionSize;
        if (addr < start || addr >= end)
            return FALSE;
        uintptr_t avail = end - addr;
        if (avail >= remaining)
            return TRUE;
        addr = end;
        remaining -= avail;
    }
    return TRUE;
}

static void audio_decode_reset_handlers(void) {
    audio_decode_handler_count = 0;
    ZeroMemory(audio_decode_handlers, sizeof(audio_decode_handlers));
}

static BOOL audio_decode_register_handler(const char *ext, RrAudioDecodeHandlerFn fn) {
    if (!ext || ext[0] != '.' || !ext[1] || !fn)
        return FALSE;
    for (int i = 0; i < audio_decode_handler_count; i++) {
        if (!_stricmp(audio_decode_handlers[i].ext, ext)) {
            audio_decode_handlers[i].decode = fn;
            return TRUE;
        }
    }
    if (audio_decode_handler_count >= RR_AUDIO_DECODE_MAX_HANDLERS)
        return FALSE;
    audio_decode_handlers[audio_decode_handler_count].ext = ext;
    audio_decode_handlers[audio_decode_handler_count].decode = fn;
    audio_decode_handler_count++;
    return TRUE;
}

static RrAudioDecodeHandlerFn audio_decode_find_handler(const char *ext) {
    if (!ext || !*ext)
        return NULL;
    for (int i = 0; i < audio_decode_handler_count; i++) {
        if (!_stricmp(audio_decode_handlers[i].ext, ext))
            return audio_decode_handlers[i].decode;
    }
    return NULL;
}

static const char *rr_decode_worker_path_ext(const RrDecodeWorkerThread *worker) {
    if (!worker || !worker->path.length)
        return NULL;
    const char *base = rr_inline_narrow_cstr(&worker->path);
    if (!base)
        return NULL;
    uint32_t pos = worker->path.length;
    while (pos > 0U) {
        --pos;
        if (base[pos] == '.')
            return base + pos;
    }
    return NULL;
}

/* Original x86 decoders take (ECX=input, EDX=bytes) with CALLER-popped stack arguments;
 * the Ogg resampler constructor also takes ratio in XMM1/XMM2. */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-parameter"
__attribute__((naked, noinline)) static unsigned
audio_call_decoder_7(void *fn, const BYTE *input, unsigned bytes, void *a0, float **pcm, int *frames,
                     char *title, void *a4, char *artist, void *a6) {
    __asm__("push %ebp\nmov %esp,%ebp\n"
            "push 44(%ebp)\npush 40(%ebp)\npush 36(%ebp)\npush 32(%ebp)\n"
            "push 28(%ebp)\npush 24(%ebp)\npush 20(%ebp)\n"
            "mov 12(%ebp),%ecx\nmov 16(%ebp),%edx\ncall *8(%ebp)\n"
            "add $28,%esp\npop %ebp\nret\n");
}
__attribute__((naked, noinline)) static unsigned
audio_call_decoder_3(void *fn, const BYTE *input, unsigned bytes, uint32_t target_rate,
                     float **pcm, int *frames) {
    __asm__("push %ebp\nmov %esp,%ebp\n"
            "push 28(%ebp)\npush 24(%ebp)\npush 20(%ebp)\n"
            "mov 12(%ebp),%ecx\nmov 16(%ebp),%edx\ncall *8(%ebp)\n"
            "add $12,%esp\npop %ebp\nret\n");
}
__attribute__((naked, noinline)) static void *flac_call_create(void *fn, double ratio) {
    __asm__("movsd 8(%esp),%xmm1\nmovapd %xmm1,%xmm2\njmp *4(%esp)\n");
}
__attribute__((naked, noinline)) static int flac_call_process(void *fn, void *state,
                                                              const float *input, int frames,
                                                              int last, int *used, float *output,
                                                              int capacity, double ratio) {
    __asm__("push %ebp\nmov %esp,%ebp\n"
            "push 44(%ebp)\npush 40(%ebp)\npush 36(%ebp)\npush 32(%ebp)\n"
            "push 28(%ebp)\npush 24(%ebp)\npush 20(%ebp)\n"
            "mov 12(%ebp),%ecx\nmov 16(%ebp),%edx\ncall *8(%ebp)\n"
            "add $28,%esp\npop %ebp\nret\n");
}
#pragma GCC diagnostic pop

static unsigned flac_stream_rate(const BYTE *data, unsigned bytes) {
    flac_declared_samples = 0;
    if (!data)
        return 0;
    if (bytes >= 10 && !memcmp(data, "ID3", 3)) {
        if ((data[6] | data[7] | data[8] | data[9]) & 128)
            return 0;
        unsigned skip = 10 + ((unsigned)data[6] << 21) + ((unsigned)data[7] << 14) +
                        ((unsigned)data[8] << 7) + data[9];
        if (data[3] == 4 && (data[5] & 16))
            skip += 10;
        if (skip > bytes)
            return 0;
        data += skip;
        bytes -= skip;
    }
    if (bytes < 42 || memcmp(data, "fLaC", 4) || (data[4] & 127) != 0 || data[5] != 0 ||
        data[6] != 0 || data[7] != 34)
        return 0;
    flac_declared_samples = ((unsigned long long)(data[21] & 0x0F) << 32) |
                            ((unsigned)data[22] << 24) | ((unsigned)data[23] << 16) |
                            ((unsigned)data[24] << 8) | data[25];
    return ((unsigned)data[18] << 12) | ((unsigned)data[19] << 4) | (data[20] >> 4);
}

static void flac_release_resampler(void *state) {
    if (!state)
        return;
    /* Same five malloc/free pairs as original Ogg cleanup at VA 0x004f8d65. */
    void **p = (void **)state;
    audio_free(p[11]);
    audio_free(p[16]);
    audio_free(p[0]);
    audio_free(p[1]);
    audio_free(state);
}

static BOOL flac_resample(float **pcm, int32_t *frames, unsigned rate) {
    if (rate == 44100)
        return TRUE;
    DWORD resample_start = GetTickCount();
    if (!rate || rate < 8000 || rate > 384000 || !pcm || !*pcm || !frames || *frames <= 0)
        return FALSE;
    const int input_frames = *frames;
    /* Match the original Ogg ratio's float division before conversion to double. */
    const double ratio = (double)(44100.f / (float)rate);
    const double expected = (double)input_frames * ratio;
    if (expected > INT_MAX / 4 - 256)
        return FALSE;
    const int capacity = (int)expected + 256;
    void *state = flac_call_create(audio_resample_create_original, ratio);
    if (!state)
        return FALSE;
    float *converted = (float *)audio_new_array((unsigned)capacity * sizeof(float));
    if (!converted) {
        flac_release_resampler(state);
        return FALSE;
    }
    int consumed = 0, produced = 0;
    BOOL ok = TRUE;
    for (unsigned calls = 0;; calls++) {
        int remaining = input_frames - consumed, chunk = remaining > 32768 ? 32768 : remaining;
        int used = 0, space = capacity - produced;
        if (calls > (unsigned)input_frames / 1024 + 1024 || space <= 0) {
            ok = FALSE;
            break;
        }
        int count = flac_call_process(audio_resample_process_original, state, *pcm + consumed,
                                      chunk, chunk == remaining, &used, converted + produced, space,
                                      ratio);
        if (count < 0 || count > space || used < 0 || used > chunk) {
            ok = FALSE;
            break;
        }
        consumed += used;
        produced += count;
        if (!used && !count) {
            if (consumed != input_frames)
                ok = FALSE;
            break;
        }
    }
    flac_release_resampler(state);
    if (!ok || !produced) {
        audio_delete_array(converted);
        return FALSE;
    }
    audio_delete_array(*pcm);
    *pcm = converted;
    *frames = produced;
    double declared = flac_declared_samples ? (double)flac_declared_samples / (double)rate : 0.0;
    double resampled = (double)produced / 44100.0;
    char message[256];
    snprintf(message, sizeof(message),
             "FLAC analysis: %u Hz -> 44100 Hz; frames %d -> %d; declared=%.3f s resampled=%.3f s "
             "delta=%+.3f s elapsed_ms=%lu",
             rate, input_frames, produced, declared, resampled, resampled - declared,
             (unsigned long)(GetTickCount() - resample_start));
    log_line(message);
    return TRUE;
}

static BYTE audio_decode_flac_handler(RrDecodeWorkerThread *worker) {
    unsigned rate = flac_stream_rate(worker->input_buf, worker->input_size);
    DWORD decode_start = GetTickCount();
    unsigned result = audio_call_decoder_7(
        audio_flac_original, worker->input_buf, worker->input_size, &worker->out_count,
        &worker->out_samples, &worker->out_count, worker->title, &worker->out_count,
        worker->artist, &worker->out_count);
    DWORD decode_ms = GetTickCount() - decode_start;
    if ((result & 255U) && rate) {
        double declared =
            flac_declared_samples ? (double)flac_declared_samples / (double)rate : 0.0;
        double decoded = worker->out_count ? (double)worker->out_count / (double)rate : 0.0;
        double delta = decoded - declared;
        if (delta < 0)
            delta = -delta;
        if (decode_ms >= 250 || (declared > 0 && delta > 0.25)) {
            char message[224];
            snprintf(message, sizeof(message),
                     "FLAC decode: %u Hz declared=%.3f s decoded=%.3f s delta=%+.3f s bytes=%u "
                     "elapsed_ms=%lu",
                     rate, declared, decoded, decoded - declared, worker->input_size,
                     (unsigned long)decode_ms);
            log_line(message);
        }
    }
    if (!(result & 255U))
        return 0;
    if (rate != 44100 && !flac_resample(&worker->out_samples, &worker->out_count, rate)) {
        log_line("FLAC analysis: resampling failed; refusing incorrect track analysis.");
        return 0;
    }
    return 1;
}

static BYTE audio_decode_mp3_handler(RrDecodeWorkerThread *worker) {
    unsigned result = audio_call_decoder_7(
        audio_mp3_original, worker->input_buf, worker->input_size,
        (void *)(uintptr_t)worker->target_rate, &worker->out_samples, &worker->out_count,
        worker->title, &worker->out_count, worker->artist, &worker->out_count);
    return (result & 255U) != 0 ? 1 : 0;
}

static BYTE audio_decode_ogg_handler(RrDecodeWorkerThread *worker) {
    unsigned result = audio_call_decoder_3(audio_ogg_original, worker->input_buf, worker->input_size,
                                           worker->target_rate, &worker->out_samples,
                                           &worker->out_count);
    return (result & 255U) != 0 ? 1 : 0;
}

static void audio_decode_register_defaults(void) {
    audio_decode_reset_handlers();
    audio_decode_register_handler(".flac", audio_decode_flac_handler);
    audio_decode_register_handler(".fla", audio_decode_flac_handler);
    audio_decode_register_handler(".mp3", audio_decode_mp3_handler);
    audio_decode_register_handler(".ogg", audio_decode_ogg_handler);
}

static BYTE audio_decode_dispatch_step(RrDecodeWorkerThread *worker) {
    if (!worker)
        return 0;
    const char *ext = rr_decode_worker_path_ext(worker);
    RrAudioDecodeHandlerFn handler = audio_decode_find_handler(ext);
    if (!handler)
        return 0;
    BYTE ok = handler(worker);
    if (audio_delete_array)
        audio_delete_array(worker->input_buf);
    worker->input_buf = NULL;
    worker->input_size = 0;
    if (!ok) {
        if (audio_delete_array)
            audio_delete_array(worker->out_samples);
        worker->out_samples = NULL;
        worker->out_count = 0;
    }
    return ok != 0 ? 1 : 0;
}

__attribute__((used, force_align_arg_pointer)) static DWORD __thiscall
audio_decode_dispatch_loop(RrDecodeWorkerThread *worker) {
    if (!worker)
        return 0;
    for (;;) {
        WaitForSingleObject((HANDLE)worker->request_event, INFINITE);
        if (worker->stop)
            return 0;
        audio_decode_dispatch_step(worker);
        SetEvent((HANDLE)worker->idle_event);
    }
}

static BOOL validate_audio_decode_dispatch(BYTE *base) {
    static const BYTE dispatch_bytes[] = {0x55, 0x8b, 0xec, 0x83, 0xe4, 0xf8, 0x83,
                                          0xec, 0x0c, 0x53, 0x56, 0x57, 0x8b, 0xf9};
    static const BYTE mp3_bytes[] = {0x55, 0x8b, 0xec, 0x83, 0xe4, 0xf8, 0x83, 0xec, 0x1c};
    static const BYTE ogg_bytes[] = {0x55, 0x8b, 0xec, 0x81, 0xec, 0x18, 0x03, 0x00, 0x00};
    static const BYTE flac_bytes[] = {0x55, 0x8b, 0xec, 0x6a, 0xff};
    static const BYTE create_bytes[] = {0x55, 0x8b, 0xec, 0x83, 0xec, 0x18, 0x66, 0x0f, 0x28, 0xc1};
    static const BYTE process_bytes[] = {0x55, 0x8b, 0xec, 0x83, 0xec, 0x28,
                                         0xf2, 0x0f, 0x10, 0x4d, 0x1c};
    if (!base)
        return FALSE;
    if (!audio_mem_readable(base + RR_RVA_DECODE_WORKER_DISPATCH, sizeof(dispatch_bytes)) ||
        memcmp(base + RR_RVA_DECODE_WORKER_DISPATCH, dispatch_bytes, sizeof(dispatch_bytes)))
        return FALSE;
    if (!audio_mem_readable(base + RR_RVA_DECODE_MP3_BUFFER, sizeof(mp3_bytes)) ||
        memcmp(base + RR_RVA_DECODE_MP3_BUFFER, mp3_bytes, sizeof(mp3_bytes)))
        return FALSE;
    if (!audio_mem_readable(base + RR_RVA_DECODE_OGG_BUFFER, sizeof(ogg_bytes)) ||
        memcmp(base + RR_RVA_DECODE_OGG_BUFFER, ogg_bytes, sizeof(ogg_bytes)))
        return FALSE;
    if (!audio_mem_readable(base + RR_RVA_DECODE_FLAC_BUFFER, sizeof(flac_bytes)) ||
        memcmp(base + RR_RVA_DECODE_FLAC_BUFFER, flac_bytes, sizeof(flac_bytes)))
        return FALSE;
    if (!audio_mem_readable(base + RR_RVA_OGG_RESAMPLE_CREATE, sizeof(create_bytes)) ||
        memcmp(base + RR_RVA_OGG_RESAMPLE_CREATE, create_bytes, sizeof(create_bytes)))
        return FALSE;
    if (!audio_mem_readable(base + RR_RVA_OGG_RESAMPLE_PROCESS, sizeof(process_bytes)) ||
        memcmp(base + RR_RVA_OGG_RESAMPLE_PROCESS, process_bytes, sizeof(process_bytes)))
        return FALSE;
    if (!audio_mem_readable(base + RR_RVA_IAT_OPERATOR_DELETE_ARRAY, sizeof(AudioFreeFn)) ||
        !audio_mem_readable(base + RR_RVA_IAT_FREE, sizeof(AudioFreeFn)))
        return FALSE;
    AudioFreeFn del_fn = *(AudioFreeFn *)(base + RR_RVA_IAT_OPERATOR_DELETE_ARRAY);
    AudioFreeFn free_fn = *(AudioFreeFn *)(base + RR_RVA_IAT_FREE);
    return del_fn != NULL && free_fn != NULL;
}

static BOOL audio_bind_original(BYTE *base) {
    if (!validate_audio_decode_dispatch(base))
        return FALSE;
    audio_mp3_original = base + RR_RVA_DECODE_MP3_BUFFER;
    audio_ogg_original = base + RR_RVA_DECODE_OGG_BUFFER;
    audio_flac_original = base + RR_RVA_DECODE_FLAC_BUFFER;
    audio_resample_create_original = base + RR_RVA_OGG_RESAMPLE_CREATE;
    audio_resample_process_original = base + RR_RVA_OGG_RESAMPLE_PROCESS;
    audio_new_array = (AudioNewFn)(base + RR_RVA_OPERATOR_NEW_ARRAY);
    audio_delete_array = *(AudioFreeFn *)(base + RR_RVA_IAT_OPERATOR_DELETE_ARRAY);
    audio_free = *(AudioFreeFn *)(base + RR_RVA_IAT_FREE);
    return audio_delete_array && audio_free;
}

static BOOL install_audio_decode_dispatch(BYTE *base) {
    if (audio_dispatch_installed)
        return TRUE;
    if (!audio_bind_original(base))
        return FALSE;
    audio_decode_register_defaults();
    BYTE *site = base + RR_RVA_DECODE_WORKER_DISPATCH;
    DWORD protection, ignored;
    if (!VirtualProtect(site, 6, PAGE_EXECUTE_READWRITE, &protection))
        return FALSE;
    intptr_t delta = (BYTE *)(uintptr_t)&audio_decode_dispatch_loop - (site + 5);
    int32_t displacement = (int32_t)delta;
    site[0] = 0xe9;
    memcpy(site + 1, &displacement, 4);
    site[5] = 0x90;
    FlushInstructionCache(GetCurrentProcess(), site, 6);
    VirtualProtect(site, 6, protection, &ignored);
    audio_dispatch_installed = TRUE;
    log_line("Audio decode worker dispatch installed (FLAC sample-rate resampling enabled).");
    return TRUE;
}

#endif /* RERIFF_AUDIO_DECODE_DISPATCH_H */
