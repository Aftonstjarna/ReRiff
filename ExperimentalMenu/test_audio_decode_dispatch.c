#ifndef UNICODE
#define UNICODE
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void log_line(const char *message) {
    (void)message;
}

#include "audio_decode_dispatch.h"

#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            fprintf(stderr, "FAIL %d: %s\n", __LINE__, #c);                                        \
            return 1;                                                                              \
        }                                                                                          \
    } while (0)

static int mock_delete_calls;
static void *mock_deleted_ptrs[8];

static void __cdecl mock_delete_array(void *p) {
    if (mock_delete_calls < 8)
        mock_deleted_ptrs[mock_delete_calls] = p;
    mock_delete_calls++;
    free(p);
}

static void __cdecl mock_free(void *p) {
    free(p);
}

static BYTE stub_custom_success(RrDecodeWorkerThread *worker) {
    float *pcm = (float *)malloc(4 * sizeof(float));
    if (!pcm)
        return 0;
    pcm[0] = 0.25f;
    pcm[1] = -0.25f;
    pcm[2] = 0.5f;
    pcm[3] = -0.5f;
    worker->out_samples = pcm;
    worker->out_count = 4;
    snprintf(worker->title, sizeof(worker->title), "Test Title");
    snprintf(worker->artist, sizeof(worker->artist), "Test Artist");
    return 1;
}

static BYTE stub_custom_fail_after_alloc(RrDecodeWorkerThread *worker) {
    float *pcm = (float *)malloc(2 * sizeof(float));
    if (!pcm)
        return 0;
    worker->out_samples = pcm;
    worker->out_count = 2;
    return 0;
}

typedef struct {
    RrDecodeWorkerThread *worker;
} LoopThreadArgs;

static DWORD WINAPI run_dispatch_loop_thread(LPVOID raw) {
    LoopThreadArgs *args = (LoopThreadArgs *)raw;
    return audio_decode_dispatch_loop(args->worker);
}

static void test_flac_header_parser(void) {
    BYTE stream[42] = {0};
    memcpy(stream, "fLaC", 4);
    stream[7] = 34;
    stream[18] = 96000 >> 12;
    stream[19] = (96000 >> 4) & 255;
    stream[20] = (96000 & 15) << 4;
    if (flac_stream_rate(stream, sizeof(stream)) != 96000)
        exit(10);
    if (flac_stream_rate(stream, 41) != 0)
        exit(11);

    BYTE tagged[52] = {0};
    memcpy(tagged, "ID3", 3);
    tagged[3] = 4;
    memcpy(tagged + 10, stream, 42);
    if (flac_stream_rate(tagged, sizeof(tagged)) != 96000)
        exit(12);
    tagged[6] = 128;
    if (flac_stream_rate(tagged, sizeof(tagged)) != 0)
        exit(13);
}

static void test_path_ext_and_registry(void) {
    RrDecodeWorkerThread w;
    ZeroMemory(&w, sizeof(w));
    memcpy(w.path.storage.inline_buf, "a.b.FLAC", 9);
    w.path.length = 8;
    w.path.capacity = 15;
    const char *ext = rr_decode_worker_path_ext(&w);
    if (!ext || strcmp(ext, ".FLAC") != 0)
        exit(20);

    const char *heap_path = "C:\\Music\\Very\\Long\\Folder\\Name\\track.opus";
    w.path.storage.heap_ptr = heap_path;
    w.path.length = (uint32_t)strlen(heap_path);
    w.path.capacity = 63;
    ext = rr_decode_worker_path_ext(&w);
    if (!ext || strcmp(ext, ".opus") != 0)
        exit(21);

    ZeroMemory(&w.path, sizeof(w.path));
    memcpy(w.path.storage.inline_buf, "no_ext", 7);
    w.path.length = 6;
    w.path.capacity = 15;
    if (rr_decode_worker_path_ext(&w) != NULL)
        exit(22);

    audio_decode_reset_handlers();
    if (!audio_decode_register_handler(".m4a", stub_custom_success))
        exit(23);
    if (!audio_decode_register_handler(".opus", stub_custom_fail_after_alloc))
        exit(24);
    if (audio_decode_find_handler(".M4A") != stub_custom_success)
        exit(25);
    if (audio_decode_find_handler(".OPUS") != stub_custom_fail_after_alloc)
        exit(26);
    if (audio_decode_find_handler(".wav") != NULL)
        exit(27);
}

static void test_dispatch_ownership_and_loop(void) {
    audio_delete_array = mock_delete_array;
    audio_free = mock_free;
    audio_decode_reset_handlers();
    audio_decode_register_handler(".m4a", stub_custom_success);
    audio_decode_register_handler(".opus", stub_custom_fail_after_alloc);

    /* 1. Unknown extension leaves caller buffers untouched. */
    RrDecodeWorkerThread w;
    ZeroMemory(&w, sizeof(w));
    BYTE *raw_unknown = (BYTE *)malloc(8);
    memcpy(w.path.storage.inline_buf, "song.wav", 9);
    w.path.length = 8;
    w.path.capacity = 15;
    w.input_buf = raw_unknown;
    w.input_size = 8;
    mock_delete_calls = 0;
    if (audio_decode_dispatch_step(&w) != 0 || mock_delete_calls != 0 || w.input_buf != raw_unknown)
        exit(30);
    free(raw_unknown);

    /* 2. Failed handler frees both input_buf and partially allocated out_samples. */
    ZeroMemory(&w, sizeof(w));
    BYTE *raw_fail = (BYTE *)malloc(16);
    memcpy(w.path.storage.inline_buf, "bad.opus", 9);
    w.path.length = 8;
    w.path.capacity = 15;
    w.input_buf = raw_fail;
    w.input_size = 16;
    mock_delete_calls = 0;
    if (audio_decode_dispatch_step(&w) != 0 || mock_delete_calls != 2 ||
        w.input_buf != NULL || w.input_size != 0 || w.out_samples != NULL || w.out_count != 0)
        exit(31);

    /* 3. Threaded dispatch loop executes request, signals idle_event, and stops cleanly. */
    ZeroMemory(&w, sizeof(w));
    w.request_event = CreateEventW(NULL, FALSE, FALSE, NULL);
    w.idle_event = CreateEventW(NULL, FALSE, FALSE, NULL);
    if (!w.request_event || !w.idle_event)
        exit(32);
    LoopThreadArgs args = {&w};
    HANDLE th = CreateThread(NULL, 0, run_dispatch_loop_thread, &args, 0, NULL);
    if (!th)
        exit(33);

    BYTE *raw_ok = (BYTE *)malloc(32);
    memcpy(w.path.storage.inline_buf, "song.m4a", 9);
    w.path.length = 8;
    w.path.capacity = 15;
    w.input_buf = raw_ok;
    w.input_size = 32;
    mock_delete_calls = 0;
    if (!SetEvent((HANDLE)w.request_event))
        exit(34);
    if (WaitForSingleObject((HANDLE)w.idle_event, 5000) != WAIT_OBJECT_0)
        exit(35);
    if (mock_delete_calls != 1 || mock_deleted_ptrs[0] != raw_ok || w.input_buf != NULL ||
        w.out_samples == NULL || w.out_count != 4 || strcmp(w.title, "Test Title") != 0 ||
        strcmp(w.artist, "Test Artist") != 0)
        exit(36);
    free(w.out_samples);
    w.out_samples = NULL;

    w.stop = 1;
    if (!SetEvent((HANDLE)w.request_event))
        exit(37);
    if (WaitForSingleObject(th, 5000) != WAIT_OBJECT_0)
        exit(38);
    DWORD exit_code = 99;
    GetExitCodeThread(th, &exit_code);
    if (exit_code != 0)
        exit(39);
    CloseHandle(th);
    CloseHandle((HANDLE)w.request_event);
    CloseHandle((HANDLE)w.idle_event);
}

int main(void) {
    test_flac_header_parser();
    test_path_ext_and_registry();
    test_dispatch_ownership_and_loop();

    BYTE *image = (BYTE *)VirtualAlloc(NULL, 0x540000, MEM_COMMIT | MEM_RESERVE,
                                       PAGE_EXECUTE_READWRITE);
    CHECK(image != NULL);
    static const BYTE dispatch_bytes[] = {0x55, 0x8b, 0xec, 0x83, 0xe4, 0xf8, 0x83,
                                          0xec, 0x0c, 0x53, 0x56, 0x57, 0x8b, 0xf9};
    static const BYTE mp3_bytes[] = {0x55, 0x8b, 0xec, 0x83, 0xe4, 0xf8, 0x83, 0xec, 0x1c};
    static const BYTE ogg_bytes[] = {0x55, 0x8b, 0xec, 0x81, 0xec, 0x18, 0x03, 0x00, 0x00};
    static const BYTE flac_bytes[] = {0x55, 0x8b, 0xec, 0x6a, 0xff};
    static const BYTE create_bytes[] = {0x55, 0x8b, 0xec, 0x83, 0xec, 0x18, 0x66, 0x0f, 0x28, 0xc1};
    static const BYTE process_bytes[] = {0x55, 0x8b, 0xec, 0x83, 0xec, 0x28,
                                         0xf2, 0x0f, 0x10, 0x4d, 0x1c};
    memcpy(image + RR_RVA_DECODE_WORKER_DISPATCH, dispatch_bytes, sizeof(dispatch_bytes));
    memcpy(image + RR_RVA_DECODE_MP3_BUFFER, mp3_bytes, sizeof(mp3_bytes));
    memcpy(image + RR_RVA_DECODE_OGG_BUFFER, ogg_bytes, sizeof(ogg_bytes));
    memcpy(image + RR_RVA_DECODE_FLAC_BUFFER, flac_bytes, sizeof(flac_bytes));
    memcpy(image + RR_RVA_OGG_RESAMPLE_CREATE, create_bytes, sizeof(create_bytes));
    memcpy(image + RR_RVA_OGG_RESAMPLE_PROCESS, process_bytes, sizeof(process_bytes));
    *(AudioFreeFn *)(image + RR_RVA_IAT_OPERATOR_DELETE_ARRAY) = mock_delete_array;
    *(AudioFreeFn *)(image + RR_RVA_IAT_FREE) = mock_free;

    CHECK(validate_audio_decode_dispatch(image));
    image[RR_RVA_DECODE_WORKER_DISPATCH] = 0x90;
    CHECK(!validate_audio_decode_dispatch(image));
    image[RR_RVA_DECODE_WORKER_DISPATCH] = 0x55;
    CHECK(install_audio_decode_dispatch(image));
    CHECK(image[RR_RVA_DECODE_WORKER_DISPATCH] == 0xe9);
    CHECK(image[RR_RVA_DECODE_WORKER_DISPATCH + 5] == 0x90);
    CHECK(audio_decode_find_handler(".flac") == audio_decode_flac_handler);
    CHECK(audio_decode_find_handler(".mp3") == audio_decode_mp3_handler);
    CHECK(audio_decode_find_handler(".ogg") == audio_decode_ogg_handler);
    VirtualFree(image, 0, MEM_RELEASE);

    puts("PASS: audio_decode_dispatch");
    return 0;
}
