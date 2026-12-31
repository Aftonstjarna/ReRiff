/* Downloads are restricted to the official GitHub release/tag names. The
 * existing transactional installer applies only after this process exits.
 *
 * The update is split into two phases so the popout dialog can check for an
 * available update without downloading or installing it:
 *   check_available_update()  - fetch release metadata, release.json and the
 *                               optional RELEASE-NOTES.md; populate a candidate.
 *   install_available_update() - download/verify SHA256SUMS and the package,
 *                                preflight, stop the server and hand off.
 * check_updates() keeps the original combined flow for the skipped-launcher
 * unattended worker and test_update_download.c. */
#include <wincrypt.h>
#include <stdlib.h>
#include <ctype.h>
#include "staging_temp.h"
#include "https_url.h"
#include "update_check_cache.h"
static void update_timing(const WCHAR *stage,ULONGLONG start){
    WCHAR line[256];_snwprintf(line,256,L"Timing: %ls %llu ms",stage,(unsigned long long)(GetTickCount64()-start));log_message(line);
}
static BOOL update_handoff=FALSE;
static BOOL stop_server(void);
static int automatic_progress_stage=PROGRESS_CHECK;

/* Cancellation is shared by the unattended progress window (automatic_update +
 * progress_cancelled) and the popout dialog's Close button (update_cancel_state).
 * A worker observes both through update_cancelled(). */
static volatile LONG update_cancel_state;
static void update_request_cancel(void){InterlockedExchange(&update_cancel_state,1);}
static void update_clear_cancel(void){InterlockedExchange(&update_cancel_state,0);}
static BOOL update_cancelled(void){
    return (automatic_update&&progress_cancelled())||InterlockedCompareExchange(&update_cancel_state,0,0)==1;
}

static BOOL update_download(HINTERNET session,const WCHAR *url,const WCHAR *destination,DWORD maximum) {
    ULONGLONG started=GetTickCount64();
    update_problem[0]=0;if(update_cancelled())return FALSE;
    int url_state=rr_url_check(url,rr_github_hosts,RR_GITHUB_HOST_COUNT);
    if(url_state!=RR_URL_OK){
        wcscpy(update_problem,url_state==RR_URL_NOT_HTTPS?L"Refused a non-HTTPS update URL.":L"Refused an untrusted update URL.");
        log_message(update_problem);return FALSE;
    }
    WCHAR current[CAP];wcsncpy(current,url,CAP-1);current[CAP-1]=0;
    HINTERNET req=NULL;DWORD error=0,code=0,size=0,read=0,written=0,total=0;BOOL ok=FALSE,created=FALSE;
    for(unsigned redirects=0;;redirects++){
        if(update_cancelled())break;
        req=InternetOpenUrlW(session,current,L"Accept: application/vnd.github+json\r\n",(DWORD)-1,
            INTERNET_FLAG_RELOAD|INTERNET_FLAG_NO_CACHE_WRITE|INTERNET_FLAG_NO_UI|INTERNET_FLAG_NO_COOKIES|INTERNET_FLAG_SECURE|INTERNET_FLAG_NO_AUTO_REDIRECT,0);
        if(!req){error=GetLastError();break;}
        size=sizeof(code);code=0;
        if(!HttpQueryInfoW(req,HTTP_QUERY_STATUS_CODE|HTTP_QUERY_FLAG_NUMBER,&code,&size,NULL)){error=GetLastError();break;}
        if(code==200)break;
        if(code==301||code==302||code==303||code==307||code==308){
            if(redirects>=5){_snwprintf(update_problem,512,L"The update download followed too many redirects and was refused.");break;}
            WCHAR location[CAP];DWORD location_size=sizeof(location);location[0]=0;
            if(!HttpQueryInfoW(req,HTTP_QUERY_LOCATION,location,&location_size,NULL)||!*location){
                _snwprintf(update_problem,512,L"The update download redirect (HTTP %lu) had no usable destination.",(unsigned long)code);break;
            }
            int redirect_state=rr_url_check(location,rr_github_hosts,RR_GITHUB_HOST_COUNT);
            if(redirect_state!=RR_URL_OK){
                _snwprintf(update_problem,512,redirect_state==RR_URL_NOT_HTTPS
                    ?L"The update download was redirected to a non-HTTPS address and was refused."
                    :L"The update download was redirected to an untrusted host and was refused.");
                break;
            }
            wcsncpy(current,location,CAP-1);current[CAP-1]=0;
            InternetCloseHandle(req);req=NULL;
            continue;
        }
        break;
    }
    if(req&&code==200){
        DWORD expected_bytes=0,expected_size=sizeof(expected_bytes);
        HttpQueryInfoW(req,HTTP_QUERY_CONTENT_LENGTH|HTTP_QUERY_FLAG_NUMBER,&expected_bytes,&expected_size,NULL);
        if(expected_bytes>maximum){_snwprintf(update_problem,512,L"The download is %.1f MiB; this launcher allows %.1f MiB. Install the newer release manually.",expected_bytes/(1024.0*1024.0),maximum/(1024.0*1024.0));}
        else {
            HANDLE file=CreateFileW(destination,GENERIC_WRITE,0,NULL,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,NULL);
            if(file==INVALID_HANDLE_VALUE)error=GetLastError();
            else {
                char block[65536];ok=created=TRUE;
                for(;;){
                    if(update_cancelled()){ok=FALSE;break;}
                    if(!InternetReadFile(req,block,sizeof(block),&read)){error=GetLastError();ok=FALSE;break;}
                    if(!read)break;
                    if(read>maximum-total){_snwprintf(update_problem,512,L"The download exceeded this launcher's %.1f MiB limit. Install the newer release manually.",maximum/(1024.0*1024.0));ok=FALSE;break;}
                    if(!WriteFile(file,block,read,&written,NULL)||written!=read){error=GetLastError();_snwprintf(update_problem,512,L"Could not save the download (system error %lu). Check disk space and folder permissions.",(unsigned long)error);ok=FALSE;break;}
                    total+=read;
                    progress_report(automatic_progress_stage,expected_bytes?(int)((ULONGLONG)total*100/expected_bytes):-1);
                }
                CloseHandle(file);
            }
        }
    }else if(req&&code==0)error=GetLastError();
    if(req)InternetCloseHandle(req);
    if(!ok){
        if(!*update_problem){if(code==404)wcscpy(update_problem,L"The release download was not found on GitHub (HTTP 404).");
            else if(code&&code!=200)_snwprintf(update_problem,512,L"GitHub refused the download (HTTP %lu).",(unsigned long)code);
            else _snwprintf(update_problem,512,L"The download could not complete (HTTP %lu, system error %lu). Check the connection and available disk space.",(unsigned long)code,(unsigned long)error);}
        update_problem[511]=0;log_message(update_problem);if(created)DeleteFileW(destination);
    }
    update_timing(L"update download request",started);
    return ok;
}

static BOOL update_digest(const WCHAR *name,const char *expected) {
    ULONGLONG started=GetTickCount64();
    HANDLE file=CreateFileW(name,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
    if(file==INVALID_HANDLE_VALUE)return FALSE;
    HCRYPTPROV provider=0;HCRYPTHASH hash=0;BOOL ok=FALSE;DWORD count=0,size=32;
    BYTE block[65536],digest[32];char hex[65];
    if(CryptAcquireContextW(&provider,NULL,NULL,PROV_RSA_AES,CRYPT_VERIFYCONTEXT)&&CryptCreateHash(provider,CALG_SHA_256,0,0,&hash)){
        ok=TRUE;
        for(;;){if(!ReadFile(file,block,sizeof(block),&count,NULL)){ok=FALSE;break;}if(!count)break;if(!CryptHashData(hash,block,count,0)){ok=FALSE;break;}}
        ok=ok&&CryptGetHashParam(hash,HP_HASHVAL,digest,&size,0);
        if(ok){for(int i=0;i<32;i++)snprintf(hex+2*i,3,"%02x",digest[i]);ok=!_stricmp(hex,expected);}
    }
    if(hash)CryptDestroyHash(hash);if(provider)CryptReleaseContext(provider,0);CloseHandle(file);update_timing(L"update checksum verification",started);return ok;
}

static BOOL update_host_path(const WCHAR *source,WCHAR *out) {
    typedef char * (__cdecl *unix_fn)(LPCWSTR);
    union {FARPROC address;unix_fn function;} convert;
    convert.address=GetProcAddress(GetModuleHandleW(L"kernel32.dll"),"wine_get_unix_file_name");
    if(!convert.address)return FALSE;
    char *value=convert.function(source);if(!value)return FALSE;
    BOOL ok=MultiByteToWideChar(CP_UTF8,0,value,-1,out,CAP)!=0;HeapFree(GetProcessHeap(),0,value);return ok;
}

static BOOL update_command(WCHAR *out,const WCHAR *work,const WCHAR *archive,const WCHAR *hash,BOOL prepare) {
    WCHAR tool[CAP],python[CAP],host_work[CAP],host_game[CAP],host_archive[CAP],system[CAP];
    _snwprintf(tool,CAP,L"%ls\\apply-client-update.py",work);tool[CAP-1]=0;
    size_t used=0;out[0]=0;
    if(is_wine()){
        WCHAR host_tool[CAP],runtime[CAP],host_runtime[CAP],start[CAP];
        if(prepare)path(runtime,L"localserver\\linux-runtime.sh");
        else _snwprintf(runtime,CAP,L"%ls\\linux-runtime.sh",work);
        runtime[CAP-1]=0;
        if(!update_host_path(runtime,host_runtime))return FALSE;
        if(!update_host_path(tool,host_tool)||!update_host_path(work,host_work)||!update_host_path(folder,host_game)
           ||(prepare&&!update_host_path(archive,host_archive)))return FALSE;
        GetSystemDirectoryW(system,CAP);
        _snwprintf(start,CAP,L"%ls\\start.exe",system);start[CAP-1]=0;
        const WCHAR *base[]={start,L"/wait",L"/unix",L"/bin/sh",host_runtime,L"update",L"--work",host_work};
        if(!rr_cmd_append_args(out,CAP,&used,base,8))return FALSE;
        if(prepare){
            const WCHAR *extra[]={L"--prepare",L"--archive",host_archive,L"--sha256",hash,L"--game-dir",host_game,L"--platform",L"linux"};
            if(!rr_cmd_append_args(out,CAP,&used,extra,9))return FALSE;
        }
    }else{
        if(prepare)path(python,L"localserver\\windows-python\\python.exe");
        else {_snwprintf(python,CAP,L"%ls\\runtime\\python.exe",work);python[CAP-1]=0;}
        if(GetFileAttributesW(python)==INVALID_FILE_ATTRIBUTES)return FALSE;
        const WCHAR *base[]={python,L"-X",L"utf8",tool,L"--work",work};
        if(!rr_cmd_append_args(out,CAP,&used,base,6))return FALSE;
        if(prepare){
            const WCHAR *extra[]={L"--prepare",L"--archive",archive,L"--sha256",hash,L"--game-dir",folder,L"--platform",L"windows"};
            if(!rr_cmd_append_args(out,CAP,&used,extra,9))return FALSE;
        }
    }
    if(prepare){
        const WCHAR *channel[]={L"--channel",requested_experimental?L"experimental":L"stable"};
        if(!rr_cmd_append_args(out,CAP,&used,channel,2))return FALSE;
    }
    return TRUE;
}

#include "release_channel.h"
#define UPDATE_JSON_LIMIT (2*1024*1024)
#define UPDATE_NOTES_CAP 65536

/* A checked release, ready for the (separate) install phase. */
typedef struct UpdateCandidate {
    BOOL available;
    WCHAR version[128];
    WCHAR tag[256];
    WCHAR release_tag_encoded[768];
    WCHAR work[CAP];
    ReleasePackage package;
    WCHAR notes[UPDATE_NOTES_CAP];
    WCHAR status_text[512];
} UpdateCandidate;

/* Normalize release notes to CRLF so the Win32 EDIT control shows every line
 * break. The source buffer holds UPDATE_NOTES_CAP WCHARs and inserting a \r
 * before each lone \n can lengthen the text, so copy through a scratch buffer
 * rather than expanding in place (which would overwrite unread characters). */
static void update_notes_crlf(WCHAR *text){
    WCHAR *copy=(WCHAR *)HeapAlloc(GetProcessHeap(),0,UPDATE_NOTES_CAP*sizeof(WCHAR));
    if(!copy)return;
    size_t out=0;
    for(size_t i=0;text[i]&&out+1<UPDATE_NOTES_CAP;i++){
        if(text[i]==L'\n'&&(i==0||text[i-1]!=L'\r')){
            if(out+2>=UPDATE_NOTES_CAP)break;
            copy[out++]=L'\r';
        }
        copy[out++]=text[i];
    }
    copy[out]=0;
    wcscpy(text,copy);
    HeapFree(GetProcessHeap(),0,copy);
}

/* Load the optional RELEASE-NOTES.md asset as UTF-16 text. The download is
 * bounded to 64 KiB of UTF-8; a missing or malformed file leaves notes empty. */
static void update_notes_load(UpdateCandidate *out,const WCHAR *file){
    out->notes[0]=0;
    HANDLE handle=CreateFileW(file,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
    if(handle==INVALID_HANDLE_VALUE)return;
    LARGE_INTEGER size;
    if(!GetFileSizeEx(handle,&size)||size.QuadPart<=0||size.QuadPart>UPDATE_NOTES_CAP){CloseHandle(handle);return;}
    char *bytes=(char *)HeapAlloc(GetProcessHeap(),0,(size_t)size.QuadPart+1);
    if(!bytes){CloseHandle(handle);return;}
    DWORD read=0;BOOL ok=ReadFile(handle,bytes,(DWORD)size.QuadPart,&read,NULL)&&read==(DWORD)size.QuadPart;CloseHandle(handle);
    if(!ok){HeapFree(GetProcessHeap(),0,bytes);return;}
    bytes[read]=0;const char *source=bytes;int length=(int)read;
    if(length>=3&&!memcmp(bytes,"\xef\xbb\xbf",3)){source+=3;length-=3;}
    int n=MultiByteToWideChar(CP_UTF8,0,source,length,out->notes,UPDATE_NOTES_CAP-1);
    HeapFree(GetProcessHeap(),0,bytes);
    if(n<=0){out->notes[0]=0;return;}
    out->notes[n]=0;update_notes_crlf(out->notes);
}

static BOOL save_auto_resume(const WCHAR *work) {
    WCHAR resume[CAP],name[CAP],launcher[CAP],game[CAP];
    _snwprintf(launcher,CAP,L"%ls\\ReRiff-Launcher.exe",folder);launcher[CAP-1]=0;
    _snwprintf(game,CAP,L"%ls\\Game.exe",folder);game[CAP-1]=0;
    size_t used=0;resume[0]=0;
    const WCHAR *args[]={launcher,L"--skip-launcher",L"--no-auto-update",L"--",game};
    if(!rr_cmd_append_args(resume,CAP,&used,args,5)||!rr_cmd_append_tail(resume,CAP,&used,game_arguments))return FALSE;
    _snwprintf(name,CAP,L"%ls\\resume-command.txt",work);name[CAP-1]=0;
    HANDLE output=CreateFileW(name,GENERIC_WRITE,0,NULL,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,NULL);DWORD written=0;
    DWORD bytes=(DWORD)(used*sizeof(WCHAR));
    BOOL ok=output!=INVALID_HANDLE_VALUE&&WriteFile(output,resume,bytes,&written,NULL)&&written==bytes;
    if(output!=INVALID_HANDLE_VALUE)CloseHandle(output);return ok;
}

/* Check-only phase: inspect published releases and populate `out`. Never
 * downloads the package or runs preflight/install. */
static BOOL check_available_update(UpdateCandidate *out) {
    ULONGLONG started=GetTickCount64();
    memset(out,0,sizeof(*out));
    update_problem[0]=update_failure[0]=update_work[0]=0;
    if(update_check_recent()){
        wcscpy(message,L"Recently checked for updates; starting installed version.");
        wcscpy(out->status_text,message);log_message(message);return TRUE;
    }
    WCHAR staging[CAP],api[CAP],metadata[CAP],url[CAP],notes_file[CAP],release_tag[768];
    char *body=NULL;GithubRelease selected={0};
    BOOL ok=FALSE;
    const WCHAR *failure=L"Could not read the GitHub release list";
    HINTERNET session=InternetOpenW(L"ReRiffLauncher/" RERIFF_VERSION,INTERNET_OPEN_TYPE_PRECONFIG,NULL,NULL,0);
    if(!session){wcscpy(message,L"Could not connect to GitHub.");wcscpy(update_failure,message);wcscpy(out->status_text,message);return FALSE;}
    body=HeapAlloc(GetProcessHeap(),0,UPDATE_JSON_LIMIT);if(!body)goto done;
    DWORD limit=15000;InternetSetOptionW(session,INTERNET_OPTION_CONNECT_TIMEOUT,&limit,sizeof(limit));
    InternetSetOptionW(session,INTERNET_OPTION_RECEIVE_TIMEOUT,&limit,sizeof(limit));
    if(!rr_staging_root(staging,CAP)||!rr_create_unique_dir(staging,L"update",out->work,CAP))goto done;
    for(unsigned page=1;;page++){
        /* GitHub returns at most 100 releases per page. Publication order can
         * differ from tag/commit order, so inspect every page before choosing. */
        _snwprintf(api,CAP,L"%ls\\release-%u.json",out->work,page);api[CAP-1]=0;
        if(requested_experimental)_snwprintf(url,CAP,L"https://api.github.com/repos/Aftonstjarna/ReRiff/releases?per_page=100&page=%u",page);
        else wcscpy(url,L"https://api.github.com/repos/Aftonstjarna/ReRiff/releases/latest");
        if(!update_download(session,url,api,UPDATE_JSON_LIMIT-1))goto done;
        FILE *file=_wfopen(api,L"rb");if(!file)goto done;
        size_t n=fread(body,1,UPDATE_JSON_LIMIT-1,file);body[n]=0;fclose(file);
        unsigned count=0;
        failure=L"GitHub returned invalid release metadata";
        if(!select_github_release(body,requested_experimental,&selected,&count))goto done;
        if(!requested_experimental||count<100)break;
        failure=L"The GitHub release list exceeded the update check limit";
        if(page>=100)goto done;
        failure=L"Could not read the next GitHub release page";
    }
    failure=requested_experimental?L"No published experimental release is available":L"No published stable release is available";
    if(!selected.flags)goto done;
    /* Metadata supplies the package identity and platform filename. Neither
     * needs to resemble the GitHub tag, or follow a particular version syntax. */
    char encoded_tag[768];
    failure=L"Could not read the selected release's package metadata";
    if(!release_tag_path(selected.tag,encoded_tag,sizeof(encoded_tag))
       ||!MultiByteToWideChar(CP_UTF8,0,encoded_tag,-1,release_tag,768))goto done;
    wcsncpy(out->release_tag_encoded,release_tag,767);out->release_tag_encoded[767]=0;
    if(!MultiByteToWideChar(CP_UTF8,0,selected.tag,-1,out->tag,255))goto done;
    out->tag[255]=0;
    _snwprintf(metadata,CAP,L"%ls\\latest-release.json",out->work);metadata[CAP-1]=0;
    _snwprintf(url,CAP,L"https://github.com/Aftonstjarna/ReRiff/releases/download/%ls/release.json",release_tag);url[CAP-1]=0;
    if(!update_download(session,url,metadata,65535))goto done;
    FILE *file=_wfopen(metadata,L"rb");if(!file)goto done;
    size_t n=fread(body,1,UPDATE_JSON_LIMIT-1,file);body[n]=0;fclose(file);
    failure=L"The selected release has invalid or unsupported update metadata, or no compatible client installer";
    if(!release_package(body,is_wine(),&out->package))goto done;
    if(!MultiByteToWideChar(CP_UTF8,0,out->package.version,-1,out->version,127))goto done;
    out->version[127]=0;
    /* Optional release notes; a missing or failed asset is not an error. */
    _snwprintf(notes_file,CAP,L"%ls\\RELEASE-NOTES.md",out->work);notes_file[CAP-1]=0;
    _snwprintf(url,CAP,L"https://github.com/Aftonstjarna/ReRiff/releases/download/%ls/RELEASE-NOTES.md",release_tag);url[CAP-1]=0;
    if(update_download(session,url,notes_file,UPDATE_NOTES_CAP))update_notes_load(out,notes_file);
    if(!release_needs_install(out->package.version,RERIFF_VERSION,requested_experimental,installed_experimental,force_auto_reinstall)){
        wcscpy(message,L"You have the latest published release on this channel.");wcscpy(out->status_text,message);
        update_check_remember();ok=TRUE;goto done;
    }
    if(automatic_update&&force_auto_reinstall&&!strcmp(out->package.version,RERIFF_VERSION))
        log_message(L"TEST: unattended reinstall of the current published version; resume will skip the update check.");
    out->available=TRUE;
    _snwprintf(out->status_text,512,L"Version %ls is available.",out->version);out->status_text[511]=0;
    wcscpy(message,out->status_text);ok=TRUE;
done:
    update_timing(L"update availability check",started);
    if(body)HeapFree(GetProcessHeap(),0,body);
    InternetCloseHandle(session);
    if(update_cancelled()){wcscpy(message,automatic_update?L"Update canceled; starting the installed game.":L"Update canceled; the installed version is unchanged.");wcscpy(out->status_text,message);return FALSE;}
    if(!ok){
        update_remember(out->work);wcsncpy(update_work,out->work,CAP-1);update_work[CAP-1]=0;
        _snwprintf(update_failure,2048,L"%ls. %ls%lsInstalled files were retained.",failure,*update_problem?update_problem:L"",*update_problem?L"\r\n":L"");update_failure[2047]=0;
        wcscpy(message,L"Update failed; installed files were retained. Open Diagnostics → View update details.");
        wcscpy(out->status_text,message);
    }
    return ok;
}

/* Install phase for an already-checked candidate: verify checksums, download,
 * preflight, stop the server and hand off to the separate updater. */
static BOOL install_available_update(const UpdateCandidate *candidate) {
    ULONGLONG started=GetTickCount64(),preflight_started=0;
    WCHAR sums[CAP],archive[CAP],url[CAP],filename[256],hash_w[65],command[CAP],name[CAP],source[CAP];
    char expected[65]="",line[1024],listed[512],sum[65],filename_u8[256];
    BOOL ok=FALSE;PROCESS_INFORMATION process;
    const WCHAR *failure=L"Could not read the release checksums";
    HINTERNET session=InternetOpenW(L"ReRiffLauncher/" RERIFF_VERSION,INTERNET_OPEN_TYPE_PRECONFIG,NULL,NULL,0);
    if(!session){wcscpy(message,L"Could not connect to GitHub.");wcscpy(update_failure,message);return FALSE;}
    DWORD limit=15000;InternetSetOptionW(session,INTERNET_OPTION_CONNECT_TIMEOUT,&limit,sizeof(limit));
    InternetSetOptionW(session,INTERNET_OPTION_RECEIVE_TIMEOUT,&limit,sizeof(limit));
    if(!MultiByteToWideChar(CP_UTF8,0,candidate->package.filename,-1,filename,255))goto done;
    filename[255]=0;
    _snwprintf(sums,CAP,L"%ls\\SHA256SUMS",candidate->work);sums[CAP-1]=0;
    _snwprintf(url,CAP,L"https://github.com/Aftonstjarna/ReRiff/releases/download/%ls/SHA256SUMS",candidate->release_tag_encoded);url[CAP-1]=0;
    post_status(L"Downloading and verifying the latest ReRiff update...");
    if(!update_download(session,url,sums,65535))goto done;
    WideCharToMultiByte(CP_UTF8,0,filename,-1,filename_u8,sizeof(filename_u8),NULL,NULL);
    FILE *file=_wfopen(sums,L"rb");if(!file)goto done;
    while(fgets(line,sizeof(line),file)){
        if(sscanf(line,"%64[0123456789abcdefABCDEF] %511s",sum,listed)==2&&strlen(sum)==64&&!strcmp(listed,filename_u8))strcpy(expected,sum);
    }fclose(file);if(!*expected)goto done;
    if(candidate->package.explicit_metadata&&_stricmp(expected,candidate->package.sha256)){
        failure=L"The package metadata and release checksum disagree";goto done;
    }
    if(candidate->package.explicit_metadata&&candidate->package.size>256ULL*1024*1024){
        failure=L"This package exceeds the download size supported by this launcher; install the newer release manually";goto done;
    }
    _snwprintf(archive,CAP,L"%ls\\%ls",candidate->work,filename);archive[CAP-1]=0;
    _snwprintf(url,CAP,L"https://github.com/Aftonstjarna/ReRiff/releases/download/%ls/%ls",candidate->release_tag_encoded,filename);url[CAP-1]=0;
    failure=L"Could not download the release package";
    automatic_progress_stage=PROGRESS_DOWNLOAD;progress_report(PROGRESS_DOWNLOAD,0);
    if(!update_download(session,url,archive,256*1024*1024))goto done;
    failure=L"The release checksum did not match";
    if(update_cancelled())goto done;progress_report(PROGRESS_VERIFY,-1);
    if(candidate->package.explicit_metadata){
        WIN32_FILE_ATTRIBUTE_DATA info;
        if(!GetFileAttributesExW(archive,GetFileExInfoStandard,&info)
            ||(((ULONGLONG)info.nFileSizeHigh<<32)|info.nFileSizeLow)!=candidate->package.size){
            failure=L"The downloaded package size does not match release metadata";goto done;
        }
    }
    if(!update_digest(archive,expected))goto done;
    if(update_cancelled())goto done;
    MultiByteToWideChar(CP_UTF8,0,expected,-1,hash_w,65);
    if(!is_wine()&&!ensure_private_python(window,folder,TRUE)){failure=L"Python setup was canceled or failed";goto done;}
    preflight_started=GetTickCount64();
    path(source,L"localserver\\apply-client-update.py");
    failure=L"Could not start installer preflight";
    progress_report(PROGRESS_PREPARE,-1);
    _snwprintf(name,CAP,L"%ls\\apply-client-update.py",candidate->work);name[CAP-1]=0;
    if(!is_wine()) {
        WCHAR policy[CAP],destination[CAP];path(policy,L"localserver\\logging_policy.py");
        _snwprintf(destination,CAP,L"%ls\\logging_policy.py",candidate->work);destination[CAP-1]=0;
        if(!CopyFileW(policy,destination,TRUE))goto done;
    }
    if((!is_wine()&&!CopyFileW(source,name,TRUE))||!update_command(command,candidate->work,archive,hash_w,TRUE)||!spawn(command,TRUE,&process))goto done;
    CloseHandle(process.hThread);CloseHandle(process.hProcess);
    /* Wine start /unix can finish before the native Unix process. Use the
     * tool's completion markers, not the start.exe exit code, on both OSes. */
    ULONGLONG deadline=GetTickCount64()+120000;
    failure=L"Installer preflight failed";
    for(;;){
        if(update_cancelled())goto done;
        _snwprintf(name,CAP,L"%ls\\failure",candidate->work);name[CAP-1]=0;
        if(GetFileAttributesW(name)!=INVALID_FILE_ATTRIBUTES)goto done;
        _snwprintf(name,CAP,L"%ls\\prepared.json",candidate->work);name[CAP-1]=0;
        if(GetFileAttributesW(name)!=INVALID_FILE_ATTRIBUTES)break;
        if(GetTickCount64()>deadline){failure=L"Installer preflight timed out after two minutes";goto done;}Sleep(100);
    }
    if(update_cancelled())goto done;
    update_timing(L"installer preflight",preflight_started);
    /* The Linux apply tool confirms owned-server shutdown directly. Wine's
     * start.exe exit status cannot establish native Unix child completion. */
    if(!is_wine()&&!stop_server()){log_message(message);failure=L"Could not stop this installation's local server";goto done;}
    failure=L"Could not start the separate updater";
    if(!update_command(command,candidate->work,archive,hash_w,FALSE))goto done;
    _snwprintf(name,CAP,L"%ls\\apply-command.txt",candidate->work);name[CAP-1]=0;
    HANDLE output=CreateFileW(name,GENERIC_WRITE,0,NULL,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,NULL);DWORD written=0;
    DWORD bytes=(DWORD)(wcslen(command)*sizeof(WCHAR));
    BOOL saved=output!=INVALID_HANDLE_VALUE&&WriteFile(output,command,bytes,&written,NULL)&&written==bytes;
    if(output!=INVALID_HANDLE_VALUE)CloseHandle(output);if(!saved)goto done;
    path(source,L"ReRiff-Updater.exe");_snwprintf(name,CAP,L"%ls\\ReRiff-Updater.exe",candidate->work);name[CAP-1]=0;
    if(!CopyFileW(source,name,TRUE))goto done;
    if(automatic_update&&!save_auto_resume(candidate->work))goto done;
    WCHAR pid_w[32];_snwprintf(pid_w,32,L"%lu",(unsigned long)GetCurrentProcessId());pid_w[31]=0;
    const WCHAR *handoff[]={name,pid_w,candidate->work,folder};
    if(!rr_cmd_build(command,CAP,handoff,4))goto done;
    if(automatic_update){if(!progress_commit())goto done;progress_report(PROGRESS_INSTALL,-1);}
    if(!spawn(command,TRUE,&process))goto done;
    CloseHandle(process.hThread);CloseHandle(process.hProcess);
    update_remember(candidate->work);update_handoff=TRUE;wcscpy(message,automatic_update?L"Installing the verified update. The game will start automatically.":L"Installing the verified update. The launcher will reopen automatically.");ok=TRUE;
done:
    update_timing(L"update installation total",started);
    InternetCloseHandle(session);
    if(update_cancelled()){wcscpy(message,automatic_update?L"Update canceled; starting the installed game.":L"Update canceled; the installed version is unchanged.");return FALSE;}
    if(!ok){
        update_remember(candidate->work);wcsncpy(update_work,candidate->work,CAP-1);update_work[CAP-1]=0;
        _snwprintf(update_failure,2048,L"%ls. %ls%lsInstalled files were retained.",failure,*update_problem?update_problem:L"",*update_problem?L"\r\n":L"");update_failure[2047]=0;
        wcscpy(message,L"Update failed; installed files were retained. Open Diagnostics → View update details.");
    }
    return ok;
}

/* Combined check + install, preserved for the skipped-launcher unattended flow
 * and test_update_download.c. */
static BOOL check_updates(void) {
    UpdateCandidate candidate;
    if(!check_available_update(&candidate))return FALSE;
    if(!candidate.available)return TRUE;
    return install_available_update(&candidate);
}
