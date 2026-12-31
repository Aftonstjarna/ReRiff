/* Private, unpredictable per-user staging directory and TOCTOU-safe temporary
 * helpers shared by the launcher, setup, updater and the local-server helpers.
 *
 * Every helper rejects FILE_ATTRIBUTE_REPARSE_POINT so a symlink or junction
 * planted at a predictable location can never redirect a write, a delete or a
 * later process launch. Unique names come from a Windows CSPRNG
 * (CryptGenRandom); when no crypto provider is available (for example a Wine
 * prefix that is still initializing) the ID falls back to mixed high-resolution
 * process/system entropy, so staging creation never hard-fails.
 *
 * Assumes the includer has already included <windows.h> and defines CAP. */
#ifndef RR_STAGING_TEMP_H
#define RR_STAGING_TEMP_H
#include <wincrypt.h>
#include <wchar.h>
#include <stddef.h>
#include <stdint.h>

/* TRUE when path is a real directory and not a reparse point. */
static inline BOOL rr_is_safe_directory(const WCHAR *path) {
    DWORD attributes = GetFileAttributesW(path);
    return attributes != INVALID_FILE_ATTRIBUTES
        && (attributes & FILE_ATTRIBUTE_DIRECTORY)
        && !(attributes & FILE_ATTRIBUTE_REPARSE_POINT);
}

/* TRUE when path is an existing regular file and not a reparse point. */
static inline BOOL rr_is_safe_regular_file(const WCHAR *path) {
    DWORD attributes = GetFileAttributesW(path);
    return attributes != INVALID_FILE_ATTRIBUTES
        && !(attributes & FILE_ATTRIBUTE_DIRECTORY)
        && !(attributes & FILE_ATTRIBUTE_REPARSE_POINT);
}

/* Fill count bytes from the Windows CSPRNG. When no crypto provider is
 * available, mix high-resolution timing, ASLR and process state and expand it
 * with a 64-bit mixing finalizer; that path only guards staging-name
 * uniqueness, while real installations always reach CryptGenRandom. */
static inline BOOL rr_crypto_random(unsigned char *bytes, size_t count) {
    HCRYPTPROV provider = 0;
    if (CryptAcquireContextW(&provider, NULL, NULL, PROV_RSA_AES, CRYPT_VERIFYCONTEXT)) {
        BOOL ok = CryptGenRandom(provider, (DWORD)count, bytes);
        CryptReleaseContext(provider, 0);
        if (ok) return TRUE;
    }
    LARGE_INTEGER counter; QueryPerformanceCounter(&counter);
    FILETIME now; GetSystemTimeAsFileTime(&now);
    ULONGLONG state = (ULONGLONG)counter.QuadPart
        ^ ((ULONGLONG)GetTickCount64() * 0x9E3779B97F4A7C15ULL)
        ^ ((((ULONGLONG)now.dwHighDateTime << 32) | now.dwLowDateTime) * 0xBF58476D1CE4E5B9ULL)
        ^ ((ULONGLONG)(uintptr_t)bytes << 21)
        ^ ((ULONGLONG)GetCurrentProcessId() << 9)
        ^ ((ULONGLONG)GetCurrentThreadId() << 37)
        ^ ((ULONGLONG)(uintptr_t)GetModuleHandleW(NULL) << 17);
    for (size_t i = 0; i < count; i++) {
        state += 0x9E3779B97F4A7C15ULL;
        state = (state ^ (state >> 30)) * 0xBF58476D1CE4E5B9ULL;
        state = (state ^ (state >> 27)) * 0x94D049BB133111EBULL;
        state = state ^ (state >> 31);
        bytes[i] = (unsigned char)state;
    }
    return TRUE;
}

/* Write up to hex_chars lowercase hex characters (capped at 32, from 128 bits
 * of randomness) followed by a NUL. The caller must provide hex_chars + 1
 * WCHARs of space. */
static inline BOOL rr_random_hex(WCHAR *out, size_t hex_chars) {
    static const WCHAR hex[] = L"0123456789abcdef";
    unsigned char bytes[16];
    if (!out) return FALSE;
    size_t count = hex_chars < sizeof(bytes) * 2 ? hex_chars : sizeof(bytes) * 2;
    size_t needed_bytes = (count + 1) / 2;
    if (needed_bytes > 0 && !rr_crypto_random(bytes, needed_bytes)) return FALSE;
    for (size_t i = 0; i < count; i++) {
        unsigned char byte = bytes[i / 2];
        out[i] = hex[(i & 1) ? (byte & 15) : (byte >> 4)];
    }
    out[count] = 0;
    return TRUE;
}

/* Create <parent>\<prefix>-<32 random hex> directly with CreateDirectoryW (no
 * GetTempFileNameW + DeleteFileW race), verifying the result is a real, non-
 * reparse-point directory. Tries up to 32 names before failing. */
static inline BOOL rr_create_unique_dir(const WCHAR *parent, const WCHAR *prefix, WCHAR *out, size_t cap) {
    for (unsigned attempt = 0; attempt < 32; attempt++) {
        WCHAR id[33];
        if (!rr_random_hex(id, 32)) return FALSE;
        if (_snwprintf(out, cap, L"%ls\\%ls-%ls", parent, prefix, id) < 0) return FALSE;
        out[cap - 1] = 0;
        if (CreateDirectoryW(out, NULL)) {
            if (rr_is_safe_directory(out)) return TRUE;
            RemoveDirectoryW(out);
            return FALSE;
        }
        if (GetLastError() != ERROR_ALREADY_EXISTS) return FALSE;
    }
    return FALSE;
}

/* Recursively remove a directory tree without following reparse points. */
static inline void rr_remove_tree_inner(const WCHAR *root, unsigned depth) {
    if (depth > 64) return;
    size_t length = wcslen(root);
    WCHAR *pattern = (WCHAR *)HeapAlloc(GetProcessHeap(), 0, (length + 3) * sizeof(WCHAR));
    if (!pattern) return;
    wcscpy(pattern, root); wcscat(pattern, L"\\*");
    WIN32_FIND_DATAW data; HANDLE list = FindFirstFileW(pattern, &data);
    HeapFree(GetProcessHeap(), 0, pattern);
    if (list == INVALID_HANDLE_VALUE) { RemoveDirectoryW(root); return; }
    do {
        if (!wcscmp(data.cFileName, L".") || !wcscmp(data.cFileName, L"..")) continue;
        size_t child_length = length + 1 + wcslen(data.cFileName) + 1;
        WCHAR *child = (WCHAR *)HeapAlloc(GetProcessHeap(), 0, child_length * sizeof(WCHAR));
        if (!child) { FindClose(list); return; }
        _snwprintf(child, child_length, L"%ls\\%ls", root, data.cFileName); child[child_length - 1] = 0;
        if ((data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && !(data.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT))
            rr_remove_tree_inner(child, depth + 1);
        else DeleteFileW(child);
        HeapFree(GetProcessHeap(), 0, child);
    } while (FindNextFileW(list, &data));
    FindClose(list); RemoveDirectoryW(root);
}
static inline void rr_remove_tree(const WCHAR *root) { rr_remove_tree_inner(root, 0); }

/* Private per-user staging base: %LOCALAPPDATA%\ReRiff\staging, or a
 * %TEMP%\ReRiff-staging fallback when LOCALAPPDATA is unset/empty. Creates the
 * components and rejects any that turn out to be reparse points. */
static inline BOOL rr_staging_root(WCHAR *out, size_t cap) {
    WCHAR base[CAP];
    DWORD length = GetEnvironmentVariableW(L"LOCALAPPDATA", base, CAP);
    if (!length || length >= CAP) {
        if (!GetTempPathW(CAP, base)) return FALSE;
    }
    BOOL local = length && length < CAP;
    if (local) {
        WCHAR app[CAP];
        if (_snwprintf(app, CAP, L"%ls\\ReRiff", base) < 0) return FALSE;
        app[CAP - 1] = 0;
        DWORD app_attr = GetFileAttributesW(app);
        if (app_attr != INVALID_FILE_ATTRIBUTES && (app_attr & FILE_ATTRIBUTE_REPARSE_POINT)) return FALSE;
        if (!CreateDirectoryW(app, NULL) && GetLastError() != ERROR_ALREADY_EXISTS) return FALSE;
        if (_snwprintf(out, cap, L"%ls\\staging", app) < 0) return FALSE;
        out[cap - 1] = 0;
    } else {
        if (_snwprintf(out, cap, L"%ls\\ReRiff-staging", base) < 0) return FALSE;
        out[cap - 1] = 0;
    }
    DWORD staging_attr = GetFileAttributesW(out);
    if (staging_attr != INVALID_FILE_ATTRIBUTES && (staging_attr & FILE_ATTRIBUTE_REPARSE_POINT)) return FALSE;
    if (!CreateDirectoryW(out, NULL) && GetLastError() != ERROR_ALREADY_EXISTS) return FALSE;
    return rr_is_safe_directory(out);
}

#endif
