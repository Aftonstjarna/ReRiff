/* HTTPS URL parsing and host allowlisting shared by the update downloader and
 * the private Python runtime bootstrap. Redirect targets are re-validated
 * against the same allowlist before they are followed, so a downgrade to HTTP,
 * an embedded userinfo bounce or a host outside the allowlist never reaches the
 * file write. Assumes the includer has already included <windows.h>. */
#ifndef RR_HTTPS_URL_H
#define RR_HTTPS_URL_H
#include <wchar.h>
#include <stddef.h>

enum {
    RR_URL_OK = 0,
    RR_URL_NOT_HTTPS = 1,   /* scheme is not https:// */
    RR_URL_BAD_HOST = 2,    /* empty host, embedded userinfo, or control chars */
    RR_URL_UNTRUSTED = 3,   /* host is not on the allowlist */
};

/* Case-insensitive comparison of `length` ASCII characters from two hosts. */
static inline BOOL rr_ascii_equal_ci(const WCHAR *a, const WCHAR *b, size_t length) {
    for (size_t i = 0; i < length; i++) {
        WCHAR ca = a[i], cb = b[i];
        if (ca >= L'A' && ca <= L'Z') ca += 32;
        if (cb >= L'A' && cb <= L'Z') cb += 32;
        if (ca != cb) return FALSE;
    }
    return TRUE;
}

/* Validate an https:// URL and check its host (everything up to the first
 * '/', ':', '?' or '#') against a NUL-terminated allowlist of exact host
 * names, case-insensitively. Returns one of RR_URL_*. */
static inline int rr_url_check(const WCHAR *url, const WCHAR *const *hosts, size_t host_count) {
    if (!url) return RR_URL_BAD_HOST;
    static const WCHAR scheme[] = L"https://";
    for (size_t i = 0; i < 8; i++) {
        WCHAR c = url[i];
        if (c >= L'A' && c <= L'Z') c += 32;
        if (c != scheme[i]) return RR_URL_NOT_HTTPS;
    }
    const WCHAR *host = url + 8;
    size_t host_length = 0;
    while (host[host_length] && host[host_length] != L'/' && host[host_length] != L':'
           && host[host_length] != L'?' && host[host_length] != L'#') {
        if (host[host_length] == L'@') return RR_URL_BAD_HOST;              /* embedded userinfo */
        if (host[host_length] < 32 || host[host_length] == 127) return RR_URL_BAD_HOST; /* control char */
        host_length++;
    }
    if (!host_length) return RR_URL_BAD_HOST;
    for (size_t i = 0; i < host_count; i++) {
        size_t length = wcslen(hosts[i]);
        if (length == host_length && rr_ascii_equal_ci(host, hosts[i], length)) return RR_URL_OK;
    }
    return RR_URL_UNTRUSTED;
}

/* Allowlist for the official GitHub release/tag downloads and redirects. */
static const WCHAR *const rr_github_hosts[] = {
    L"github.com",
    L"api.github.com",
    L"objects.githubusercontent.com",
    L"release-assets.githubusercontent.com",
    L"github-releases.githubusercontent.com",
    L"codeload.github.com",
    L"uploads.github.com",
};
#define RR_GITHUB_HOST_COUNT (sizeof(rr_github_hosts) / sizeof(rr_github_hosts[0]))

/* Allowlist for the private Python runtime download. */
static const WCHAR *const rr_python_hosts[] = { L"www.python.org", L"python.org" };
#define RR_PYTHON_HOST_COUNT (sizeof(rr_python_hosts) / sizeof(rr_python_hosts[0]))

#endif
