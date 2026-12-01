/* Shared, bounded Windows command-line assembly.
 *
 * These helpers produce a command line that CommandLineToArgvW (and
 * CreateProcessW's lpCommandLine parser) round-trips exactly. Every argument is
 * quoted, and runs of backslashes that precede an embedded quote or the closing
 * quote are doubled, matching the parser's rules. Callers must check every
 * append; a truncated command line is refused (FALSE) rather than emitted with
 * a dropped closing quote.
 *
 * Assumes the includer has already included <windows.h> (WCHAR, BOOL). */
#ifndef RR_COMMAND_LINE_H
#define RR_COMMAND_LINE_H
#include <wchar.h>
#include <string.h>
#include <stddef.h>

/* Append one character, keeping the buffer NUL-terminated. Returns FALSE when
 * the character would not fit. */
static inline BOOL rr_cmd_append_char(WCHAR *out, size_t cap, size_t *used, WCHAR ch) {
    if (!out || !used || cap < 2 || *used >= cap - 1) return FALSE;
    out[(*used)++] = ch;
    out[*used] = 0;
    return TRUE;
}

/* Append one argument, adding a separating space when the command line already
 * contains text. The argument is always quoted and backslashes are doubled
 * before embedded quotes and the closing quote. Returns FALSE when the whole
 * argument (including the closing quote) does not fit; the buffer is then left
 * in a state the caller must not use. */
static inline BOOL rr_cmd_append_arg(WCHAR *out, size_t cap, size_t *used, const WCHAR *arg) {
    if (!out || !used || !arg) return FALSE;
    size_t needed = *used;
    if (needed) needed++;                 /* separating space */
    needed += 2;                          /* surrounding quotes */
    for (const WCHAR *cursor = arg; ; ) {
        size_t slashes = 0;
        while (*cursor == L'\\') { slashes++; cursor++; }
        needed += (*cursor == L'"' || !*cursor) ? slashes * 2 : slashes;
        if (!*cursor) break;
        if (*cursor == L'"') needed++;    /* escape the embedded quote */
        needed++;                         /* the character itself */
        cursor++;
    }
    if (needed >= cap) return FALSE;      /* + terminator must fit in cap */
    if (*used) out[(*used)++] = L' ';
    out[(*used)++] = L'"';
    for (const WCHAR *cursor = arg; ; ) {
        size_t slashes = 0;
        while (*cursor == L'\\') { slashes++; cursor++; }
        size_t copies = (*cursor == L'"' || !*cursor) ? slashes * 2 : slashes;
        for (size_t i = 0; i < copies; i++) out[(*used)++] = L'\\';
        if (!*cursor) break;
        if (*cursor == L'"') out[(*used)++] = L'\\';
        out[(*used)++] = *cursor++;
    }
    out[(*used)++] = L'"';
    out[*used] = 0;
    return TRUE;
}

/* Append several arguments to an existing command line. */
static inline BOOL rr_cmd_append_args(WCHAR *out, size_t cap, size_t *used, const WCHAR *const *args, size_t count) {
    for (size_t i = 0; i < count; i++)
        if (!rr_cmd_append_arg(out, cap, used, args[i])) return FALSE;
    return TRUE;
}

/* Append a pre-serialized argument tail (already quoted and space-separated)
 * verbatim, adding a separating space when the command line is non-empty. An
 * empty tail is a no-op. */
static inline BOOL rr_cmd_append_tail(WCHAR *out, size_t cap, size_t *used, const WCHAR *tail) {
    if (!out || !used || !tail || !*tail) return TRUE;
    size_t length = wcslen(tail);
    size_t extra = (*used > 0) ? 1 : 0;
    if (*used + extra + length >= cap) return FALSE;
    if (extra && !rr_cmd_append_char(out, cap, used, L' ')) return FALSE;
    wcscpy(out + *used, tail);
    *used += length;
    return TRUE;
}

/* Build a full command line from an argument list, from scratch. */
static inline BOOL rr_cmd_build(WCHAR *out, size_t cap, const WCHAR *const *args, size_t count) {
    size_t used = 0;
    if (out) out[0] = 0;
    return rr_cmd_append_args(out, cap, &used, args, count);
}

#endif
