#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <wininet.h>
#include <wchar.h>
#include <string.h>
/* Scripted redirect mock: each InternetOpenUrlW consumes the next step's
 * status plus optional Location; the final step repeats so an unbounded
 * redirect chain can be exercised. `open_calls` counts real request opens. */
static DWORD statuses[16];
static const WCHAR *locations[16];
static int total_steps, open_calls, current;
static DWORD length;
static BOOL consumed;
static HINTERNET WINAPI fake_open(HINTERNET h,LPCWSTR u,LPCWSTR headers,DWORD n,DWORD flags,DWORD_PTR context){
    (void)h;(void)u;(void)headers;(void)n;(void)flags;(void)context;
    current=total_steps?(open_calls<total_steps?open_calls:total_steps-1):0;
    open_calls++;consumed=FALSE;return (HINTERNET)1;
}
static BOOL WINAPI fake_query(HINTERNET h,DWORD type,LPVOID out,LPDWORD size,LPDWORD index){
    (void)h;(void)index;
    if((type&0xffff)==HTTP_QUERY_STATUS_CODE){*(DWORD *)out=statuses[current];*size=sizeof(DWORD);return TRUE;}
    if((type&0xffff)==HTTP_QUERY_CONTENT_LENGTH){*(DWORD *)out=length;return TRUE;}
    if((type&0xffff)==HTTP_QUERY_LOCATION){
        const WCHAR *loc=locations[current];if(!loc)return FALSE;
        DWORD need=(DWORD)(wcslen(loc)+1)*sizeof(WCHAR);if(need>*size)return FALSE;
        memcpy(out,loc,need);*size=need;return TRUE;
    }
    return FALSE;
}
static BOOL WINAPI fake_read(HINTERNET h,LPVOID out,DWORD size,LPDWORD count){(void)h;(void)size;*count=consumed?0:4;if(*count)memcpy(out,"test",4);consumed=TRUE;return TRUE;}
static BOOL WINAPI fake_close(HINTERNET h){(void)h;return TRUE;}
#define InternetOpenUrlW fake_open
#define HttpQueryInfoW fake_query
#define InternetReadFile fake_read
#define InternetCloseHandle fake_close
#define wWinMain LauncherMainForTest
#include "launcher.c"
#undef wWinMain
#define CHECK(c) do{if(!(c)){printf("FAIL %d: %s\n",__LINE__,#c);return 1;}}while(0)
static void scenario_reset(void){total_steps=open_calls=current=0;length=0;consumed=FALSE;}
static void scenario_step(DWORD status,const WCHAR *location){if(total_steps<16){statuses[total_steps]=status;locations[total_steps]=location;total_steps++;}}
int main(void){
    WCHAR tmp[CAP],dest[CAP];CHECK(GetTempPathW(CAP,tmp));CHECK(GetTempFileNameW(tmp,L"rud",0,folder));CHECK(DeleteFileW(folder)&&CreateDirectoryW(folder,NULL));
    path(ini,L"server.ini");CHECK(WritePrivateProfileStringW(L"diagnostics",L"logging_enabled",L"false",ini));path(dest,L"package.run");
    const WCHAR *allowed=L"https://github.com/Aftonstjarna/ReRiff/releases/download/v1.0.0/pkg";
    /* Non-HTTPS and untrusted-host initial URLs are refused before any open. */
    scenario_reset();CHECK(!update_download(NULL,L"http://github.com/Aftonstjarna/ReRiff/releases/download/v1.0.0/pkg",dest,100));CHECK(wcsstr(update_problem,L"non-HTTPS")&&open_calls==0&&GetFileAttributesW(dest)==INVALID_FILE_ATTRIBUTES);
    scenario_reset();CHECK(!update_download(NULL,L"https://example.invalid/package",dest,100));CHECK(wcsstr(update_problem,L"untrusted")&&open_calls==0&&GetFileAttributesW(dest)==INVALID_FILE_ATTRIBUTES);
    /* Declared and streamed size limits, and an HTTP 404, on an allowed host. */
    scenario_reset();scenario_step(200,NULL);length=140924930;CHECK(!update_download(NULL,allowed,dest,64*1024*1024));CHECK(wcsstr(update_problem,L"64.0 MiB")&&GetFileAttributesW(dest)==INVALID_FILE_ATTRIBUTES);
    scenario_reset();scenario_step(200,NULL);length=0;CHECK(!update_download(NULL,allowed,dest,1));CHECK(wcsstr(update_problem,L"limit")&&GetFileAttributesW(dest)==INVALID_FILE_ATTRIBUTES);
    scenario_reset();scenario_step(404,NULL);CHECK(!update_download(NULL,allowed,dest,100));CHECK(wcsstr(update_problem,L"not found")&&wcsstr(update_problem,L"404"));
    /* Successful download, then preservation of a pre-existing destination. */
    scenario_reset();scenario_step(200,NULL);length=4;CHECK(update_download(NULL,allowed,dest,100));CHECK(!*update_problem);
    scenario_reset();scenario_step(200,NULL);length=0;CHECK(!update_download(NULL,allowed,dest,1));CHECK(GetFileAttributesW(dest)!=INVALID_FILE_ATTRIBUTES);DeleteFileW(dest);
    /* A 302 downgrade to HTTP, or to an untrusted host, is refused untouched. */
    scenario_reset();scenario_step(302,L"http://objects.githubusercontent.com/pkg");CHECK(!update_download(NULL,allowed,dest,100));CHECK(wcsstr(update_problem,L"non-HTTPS")&&GetFileAttributesW(dest)==INVALID_FILE_ATTRIBUTES);
    scenario_reset();scenario_step(302,L"https://evil.example/pkg");CHECK(!update_download(NULL,allowed,dest,100));CHECK(wcsstr(update_problem,L"untrusted")&&GetFileAttributesW(dest)==INVALID_FILE_ATTRIBUTES);
    /* A 302 to an allowed host follows and completes. */
    scenario_reset();scenario_step(302,L"https://objects.githubusercontent.com/pkg");scenario_step(200,NULL);length=4;CHECK(update_download(NULL,allowed,dest,100));CHECK(!*update_problem&&GetFileAttributesW(dest)!=INVALID_FILE_ATTRIBUTES);DeleteFileW(dest);
    /* A chain longer than five redirects is refused untouched. */
    scenario_reset();scenario_step(302,L"https://objects.githubusercontent.com/pkg");CHECK(!update_download(NULL,allowed,dest,100));CHECK(wcsstr(update_problem,L"redirect")&&GetFileAttributesW(dest)==INVALID_FILE_ATTRIBUTES);
    DeleteFileW(dest);DeleteFileW(ini);python_remove_stage(folder);CHECK(GetFileAttributesW(folder)==INVALID_FILE_ATTRIBUTES);
    puts("PASS: HTTPS host allowlist, redirect downgrade and untrusted-host refusal, bounded redirect chains, size-limit reasons, HTTP errors, successful download and destination preservation.");return 0;
}
