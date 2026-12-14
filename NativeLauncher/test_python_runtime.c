#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <wininet.h>
#include <wchar.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#define CAP 32768
#include "python_runtime.h"
#define CHECK(c) do{if(!(c)){printf("FAIL %d: %s\n",__LINE__,#c);return 1;}}while(0)
static unsigned prompts;
static int WINAPI decline(HWND owner,LPCWSTR text,LPCWSTR title,UINT flags){(void)owner;(void)title;if(!(flags&MB_YESNO)||!wcsstr(text,L"private Python"))abort();prompts++;return IDNO;}
int main(int argc,char **argv){
    WCHAR temporary[CAP],root[CAP],escaped[64];CHECK(GetTempPathW(CAP,temporary));CHECK(GetTempFileNameW(temporary,L"rrp",0,root));CHECK(DeleteFileW(root)&&CreateDirectoryW(root,NULL));
    python_runtime_prompt=decline;
    CHECK(!ensure_private_python(NULL,root,FALSE)&&prompts==0);
    CHECK(!ensure_private_python(NULL,root,TRUE)&&prompts==1);
    WCHAR local[CAP];_snwprintf(local,CAP,L"%ls\\localserver",root);CHECK(GetFileAttributesW(local)==INVALID_FILE_ATTRIBUTES);
    CHECK(python_ps_literal(L"C:\\test's folder",escaped,64)&&!wcscmp(escaped,L"C:\\test''s folder"));
    CHECK(!python_ps_literal(L"long",escaped,2));
    /* rr_random_hex: honor requested character count (even/odd, capped at 32)
     * without writing past out[expected]. */
    CHECK(!rr_random_hex(NULL,16));
    const size_t hex_lengths[]={0,1,7,8,15,16,31,32,48};
    for(size_t k=0;k<sizeof(hex_lengths)/sizeof(hex_lengths[0]);k++){
        size_t req=hex_lengths[k],expected=req<32?req:32;
        WCHAR buf[40];
        for(size_t j=0;j<40;j++)buf[j]=0x5A5A;
        CHECK(rr_random_hex(buf,req));
        CHECK(wcslen(buf)==expected);
        for(size_t j=0;j<expected;j++)CHECK((buf[j]>='0'&&buf[j]<='9')||(buf[j]>='a'&&buf[j]<='f'));
        CHECK(buf[expected]==0);
        for(size_t j=expected+1;j<40;j++)CHECK(buf[j]==0x5A5A);
    }
    /* rr_create_unique_dir: distinct 32-hex names under a real directory, and
     * refusal of a non-existent parent. */
    WCHAR probe_a[CAP],probe_b[CAP],missing[CAP];
    CHECK(_snwprintf(missing,CAP,L"%ls\\no-such-parent",root)>0);
    CHECK(!rr_create_unique_dir(missing,L"probe",probe_a,CAP));
    CHECK(rr_create_unique_dir(root,L"probe",probe_a,CAP));
    CHECK(rr_create_unique_dir(root,L"probe",probe_b,CAP));
    CHECK(wcscmp(probe_a,probe_b)!=0);
    CHECK(rr_is_safe_directory(probe_a)&&rr_is_safe_directory(probe_b));
    WCHAR *suffix=wcsrchr(probe_a,L'-');
    CHECK(suffix&&wcslen(suffix+1)==32);
    for(int i=1;suffix[i];i++)CHECK((suffix[i]>='0'&&suffix[i]<='9')||(suffix[i]>='a'&&suffix[i]<='f'));
    if(argc==2){WCHAR runtime[CAP];CHECK(MultiByteToWideChar(CP_UTF8,0,argv[1],-1,runtime,CAP));CHECK(private_python_ready(runtime));}
    WCHAR deep[CAP],mid[CAP],file[CAP];
    CHECK(_snwprintf(mid,CAP,L"%ls\\a",root)>0);CHECK(CreateDirectoryW(mid,NULL));
    CHECK(_snwprintf(deep,CAP,L"%ls\\b",mid)>0);CHECK(CreateDirectoryW(deep,NULL));
    CHECK(_snwprintf(file,CAP,L"%ls\\nested.txt",deep)>0);HANDLE handle=CreateFileW(file,GENERIC_WRITE,0,NULL,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,NULL);CHECK(handle!=INVALID_HANDLE_VALUE);CloseHandle(handle);
    python_remove_stage(root);CHECK(GetFileAttributesW(root)==INVALID_FILE_ATTRIBUTES);
    puts("PASS: Python consent, headless refusal, no files on decline, PowerShell path quoting, unique random staging directories, bounded stage removal and optional pinned-runtime verification");return 0;
}
