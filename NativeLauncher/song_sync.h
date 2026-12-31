/* Exact-file identity handshake for the game's existing v19 song cache.
 * Cache layout: 16-byte header, seven NUL-terminated UTF-8 strings and 29
 * scalar bytes per record. Derived from original gaSaveGame.writeSongCache.
 * Never sends local filenames, audio bytes, scores or account credentials. */
#include <shlobj.h>
#include <wincrypt.h>
/* MinGW winhttp.h conflicts with wininet.h on HTTP_VERSION_INFO. These are
 * the WinHTTP declarations used here; handles use the wininet HINTERNET type. */
#define WINHTTP_ACCESS_TYPE_NO_PROXY 1
#define WINHTTP_NO_PROXY_NAME ((LPCWSTR)0)
#define WINHTTP_NO_PROXY_BYPASS ((LPCWSTR)0)
#define WINHTTP_FLAG_SECURE 0x00800000
#define WINHTTP_NO_REFERER ((LPCWSTR)0)
#define WINHTTP_DEFAULT_ACCEPT_TYPES ((LPCWSTR*)0)
#define WINHTTP_NO_REQUEST_DATA ((LPVOID)0)
#define WINHTTP_QUERY_STATUS_CODE 19
#define WINHTTP_QUERY_FLAG_NUMBER 0x20000000
#define WINHTTP_HEADER_NAME_BY_INDEX ((LPCWSTR)0)
#define WINHTTP_NO_HEADER_INDEX ((LPDWORD)0)
extern HINTERNET WINAPI WinHttpOpen(LPCWSTR,DWORD,LPCWSTR,LPCWSTR,DWORD);
extern HINTERNET WINAPI WinHttpConnect(HINTERNET,LPCWSTR,INTERNET_PORT,DWORD);
extern HINTERNET WINAPI WinHttpOpenRequest(HINTERNET,LPCWSTR,LPCWSTR,LPCWSTR,LPCWSTR,LPCWSTR*,DWORD);
extern BOOL WINAPI WinHttpSendRequest(HINTERNET,LPCWSTR,DWORD,LPVOID,DWORD,DWORD,DWORD_PTR);
extern BOOL WINAPI WinHttpReceiveResponse(HINTERNET,LPVOID);
extern BOOL WINAPI WinHttpQueryHeaders(HINTERNET,DWORD,LPCWSTR,LPVOID,LPDWORD,LPDWORD);
extern BOOL WINAPI WinHttpReadData(HINTERNET,LPVOID,DWORD,LPDWORD);
extern BOOL WINAPI WinHttpCloseHandle(HINTERNET);
extern BOOL WINAPI WinHttpSetTimeouts(HINTERNET,int,int,int,int);
extern BOOL WINAPI WinHttpCrackUrl(LPCWSTR,DWORD,DWORD,LPURL_COMPONENTS);
#include <stdlib.h>
#if defined(__GNUC__)
#pragma GCC diagnostic ignored "-Wunused-function"
#endif

typedef struct { char *data; size_t used, capacity; BOOL failed; } SongBuffer;
static DWORD song_timeout=5000;
static void song_append(SongBuffer *b, const char *s) {
    size_t n=strlen(s);
    if(b->failed)return;
    if(b->used+n+1>8*1024*1024){b->failed=TRUE;return;}
    if(b->used+n+1>b->capacity){
        size_t cap=(b->used+n+1)*2;
        char *p=(char*)realloc(b->data,cap);
        if(!p){b->failed=TRUE;return;}b->data=p;b->capacity=cap;
    }
    memcpy(b->data+b->used,s,n+1);b->used+=n;
}
static void song_json(SongBuffer *b,const char *s) {
    song_append(b,"\"");
    for(;*s;s++){
        unsigned char c=(unsigned char)*s;char escaped[8];
        if(c=='"'||c=='\\'){escaped[0]='\\';escaped[1]=(char)c;escaped[2]=0;}
        else if(c<32)snprintf(escaped,sizeof(escaped),"\\u%04x",c);
        else{escaped[0]=(char)c;escaped[1]=0;}
        song_append(b,escaped);
    }
    song_append(b,"\"");
}

#include "song_hash_cache.h"

static BOOL song_hash(const char *filename,char hex[65]) {
    WCHAR name[CAP];
    if(strncmp(filename,"hst:",4))return FALSE;
    if(!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,filename+4,-1,name,CAP))return FALSE;
    HANDLE file=CreateFileW(name,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL|FILE_FLAG_SEQUENTIAL_SCAN,NULL);
    if(file==INVALID_HANDLE_VALUE)return FALSE;
    BY_HANDLE_FILE_INFORMATION identity;BYTE key[32];
    BOOL cacheable=GetFileInformationByHandle(file,&identity)&&song_path_key(name,key);
    if(cacheable&&song_hash_cached(key,&identity,hex)){CloseHandle(file);return TRUE;}
    song_hash_reads++;
    HCRYPTHASH hash=0;BOOL ok=FALSE;
    BYTE digest[32],block[65536];DWORD count=0,size=sizeof(digest);
    LARGE_INTEGER before_size,after_size;FILETIME before_time,after_time;
    if(GetFileSizeEx(file,&before_size)&&GetFileTime(file,NULL,NULL,&before_time)
       &&song_crypto_ready()&&CryptCreateHash(song_crypto_provider,CALG_SHA_256,0,0,&hash)){
        BOOL reading=TRUE;
        for(;;){
            if(!ReadFile(file,block,sizeof(block),&count,NULL)){reading=FALSE;break;}
            if(!count)break;
            if(!CryptHashData(hash,block,count,0)){reading=FALSE;break;}
        }
        if(reading&&GetFileSizeEx(file,&after_size)&&GetFileTime(file,NULL,NULL,&after_time)
           &&before_size.QuadPart==after_size.QuadPart&&!CompareFileTime(&before_time,&after_time)
           &&CryptGetHashParam(hash,HP_HASHVAL,digest,&size,0)){
            for(int i=0;i<32;i++)snprintf(hex+2*i,3,"%02x",digest[i]);
            ok=TRUE;
        }
    }
    if(hash)CryptDestroyHash(hash);
    if(ok&&cacheable)song_hash_store(key,&identity,hex);
    CloseHandle(file);return ok;
}

static BOOL song_request(HINTERNET session,const WCHAR *base,const char *body,WCHAR *server_id,size_t server_id_cap) {
    if(!session)return FALSE;
    const WCHAR *p=base;INTERNET_PORT port=0;BOOL secure=FALSE;
    if(!wcsncmp(p,L"http://",7)){p+=7;port=80;}
    else if(!wcsncmp(p,L"https://",8)){p+=8;port=443;secure=TRUE;}
    else return FALSE;
    const WCHAR *slash=wcschr(p,L'/');size_t host_length=slash?(size_t)(slash-p):wcslen(p);
    if(!host_length||host_length>=1024)return FALSE;
    WCHAR host[1024];wcsncpy(host,p,host_length);host[host_length]=0;
    WCHAR *colon=wcschr(host,L':');
    if(colon){*colon=0;WCHAR *end=NULL;unsigned long value=wcstoul(colon+1,&end,10);if(!end||*end||!value||value>65535)return FALSE;port=(INTERNET_PORT)value;}
    HINTERNET connection=WinHttpConnect(session,host,port,0);
    DWORD flags=secure?WINHTTP_FLAG_SECURE:0;
    HINTERNET req=connection?WinHttpOpenRequest(connection,body?L"POST":L"GET",body?L"/reriff/songs/register":L"/classes/Version",NULL,WINHTTP_NO_REFERER,WINHTTP_DEFAULT_ACCEPT_TYPES,flags):NULL;
    BOOL ok=FALSE;DWORD code=0,size=sizeof(code);
    if(req){
        DWORD body_size=body?(DWORD)strlen(body):0;
        if(WinHttpSendRequest(req,body?L"Content-Type: application/json\r\n":NULL,-1L,
            body?(LPVOID)body:WINHTTP_NO_REQUEST_DATA,body_size,body_size,0)
            &&WinHttpReceiveResponse(req,NULL)
            &&WinHttpQueryHeaders(req,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,WINHTTP_HEADER_NAME_BY_INDEX,&code,&size,WINHTTP_NO_HEADER_INDEX))
            ok=code==200;
        if(ok&&!body){
            char response[16385];DWORD used=0,count=0;BOOL reading=TRUE;
            while(used<sizeof(response)-1){
                if(!WinHttpReadData(req,response+used,(DWORD)sizeof(response)-1-used,&count)){reading=FALSE;break;}
                if(!count)break;used+=count;
            }
            response[used]=0;char *first=response;while(*first==' '||*first=='\t'||*first=='\r'||*first=='\n')first++;
            ok=reading&&*first=='{'&&strstr(response,"\"results\"")!=NULL;
            if(server_id&&server_id_cap){
                server_id[0]=0;
                char *marker=strstr(response,"\"ServerID\"");
                if(marker){char *colon2=strchr(marker,':');if(colon2){char *q=colon2+1;while(*q==' '||*q=='\t')q++;if(*q=='\"'){q++;size_t n=0;while(q[n]&&q[n]!='\"'&&n+1<server_id_cap){server_id[n]=(WCHAR)(unsigned char)q[n];n++;}server_id[n]=0;}}}
            }
        }
    }
    if(req)WinHttpCloseHandle(req);if(connection)WinHttpCloseHandle(connection);
    return ok;
}

/* Per-server v19 song cache. The game has one cache.bin, so the launcher
 * swaps in the cache for the selected server identity. Singleplayer is its
 * own identity and is never registered with a remote catalog. */
static BOOL song_cache_paths(const WCHAR *key,WCHAR *cache,WCHAR *sidecar) {
    WCHAR appdata[MAX_PATH],directory[MAX_PATH];
    if(FAILED(SHGetFolderPathW(NULL,CSIDL_APPDATA,NULL,SHGFP_TYPE_CURRENT,appdata)))return FALSE;
    _snwprintf(directory,MAX_PATH,L"%ls\\Octane\\DAT",appdata);directory[MAX_PATH-1]=0;
    SHCreateDirectoryExW(NULL,directory,NULL);
    _snwprintf(cache,CAP,L"%ls\\cache.bin",directory);cache[CAP-1]=0;
    _snwprintf(sidecar,CAP,L"%ls\\cache.%ls.bin",directory,key);sidecar[CAP-1]=0;
    return cache[CAP-1]==0&&sidecar[CAP-1]==0;
}
static BOOL song_cache_read(const WCHAR *path,char **data,DWORD *size) {
    HANDLE file=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,NULL,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
    if(file==INVALID_HANDLE_VALUE)return FALSE;
    DWORD length=GetFileSize(file,NULL),read=0;
    if(length<16||length>16*1024*1024){CloseHandle(file);return FALSE;}
    char *bytes=(char*)malloc(length);
    if(!bytes){CloseHandle(file);return FALSE;}
    BOOL ok=ReadFile(file,bytes,length,&read,NULL)&&read==length;
    CloseHandle(file);
    if(!ok){free(bytes);return FALSE;}
    *data=bytes;*size=length;return TRUE;
}
static BOOL song_cache_write(const WCHAR *path,const char *data,DWORD size) {
    WCHAR temporary[CAP];_snwprintf(temporary,CAP,L"%ls.tmp-%lu",path,(unsigned long)GetCurrentProcessId());temporary[CAP-1]=0;
    HANDLE file=CreateFileW(temporary,GENERIC_WRITE,0,NULL,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,NULL);
    if(file==INVALID_HANDLE_VALUE)return FALSE;
    DWORD wrote=0;BOOL ok=WriteFile(file,data,size,&wrote,NULL)&&wrote==size&&FlushFileBuffers(file);
    CloseHandle(file);
    if(ok)ok=MoveFileExW(temporary,path,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=0;
    if(!ok)DeleteFileW(temporary);
    return ok;
}
static BOOL song_cache_bundled(const char *data,DWORD size,char **output,DWORD *out_size) {
    if(size<16)return FALSE;
    DWORD header[4];memcpy(header,data,16);
    if(header[0]!=1128350512||header[1]!=19||header[3]!=18||header[2]>10000)return FALSE;
    char *result=(char*)malloc(size);
    if(!result)return FALSE;
    memcpy(result,data,16);
    DWORD cursor=16,target=16,count=0;
    for(DWORD i=0;i<header[2];i++){
        DWORD start=cursor;
        for(int field=0;field<7;field++){
            char *zero=(char*)memchr(data+cursor,0,size-cursor);
            if(!zero){free(result);return FALSE;}
            cursor=(DWORD)(zero-data)+1;
        }
        if(size-cursor<29){free(result);return FALSE;}
        cursor+=29;
        if(strncmp(data+start,"hst:",4)){DWORD length=cursor-start;memcpy(result+target,data+start,length);target+=length;count++;}
    }
    if(cursor!=size){free(result);return FALSE;}
    memcpy(result+8,&count,4);
    *output=result;*out_size=target;return TRUE;
}
static BOOL song_cache_prepare(const WCHAR *key) {
    WCHAR cache[CAP],sidecar[CAP],sp_sidecar[CAP];
    if(!song_cache_paths(key,cache,sidecar)||!song_cache_paths(L"singleplayer",cache,sp_sidecar))return FALSE;
    char *data=NULL;DWORD size=0;BOOL have=song_cache_read(cache,&data,&size);
    if(have&&GetFileAttributesW(sp_sidecar)==INVALID_FILE_ATTRIBUTES)song_cache_write(sp_sidecar,data,size);
    BOOL result=TRUE;
    if(GetFileAttributesW(sidecar)!=INVALID_FILE_ATTRIBUTES)result=CopyFileW(sidecar,cache,FALSE)!=0;
    else if(!_wcsicmp(key,L"singleplayer")){if(have)result=song_cache_write(sidecar,data,size);}
    else if(have){char *filtered=NULL;DWORD filtered_size=0;if(song_cache_bundled(data,size,&filtered,&filtered_size)){result=song_cache_write(cache,filtered,filtered_size);free(filtered);}}
    free(data);return result;
}
static BOOL song_cache_commit(const WCHAR *key) {
    WCHAR cache[CAP],sidecar[CAP];if(!song_cache_paths(key,cache,sidecar))return FALSE;
    char *data=NULL;DWORD size=0;if(!song_cache_read(cache,&data,&size))return FALSE;
    BOOL ok=song_cache_write(sidecar,data,size);free(data);return ok;
}
static BOOL song_cache_safe(const WCHAR *value) {
    if(!value||!*value)return FALSE;size_t length=0;
    for(const WCHAR *p=value;*p;p++,length++){
        if(length>=120)return FALSE;
        WCHAR c=*p;if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-'||c=='_'))return FALSE;
    }
    return TRUE;
}
static void song_cache_hashed(const WCHAR *value,WCHAR *key,size_t capacity) {
    unsigned long long hash=1469598103934665603ULL;
    for(const WCHAR *p=value;*p;p++){hash^=(unsigned long long)(unsigned int)*p;hash*=1099511628211ULL;}
    _snwprintf(key,capacity,L"server-%016llx",hash);key[capacity-1]=0;
}
static void song_cache_key_for(const WCHAR *server_id,WCHAR *key,size_t capacity) {
    if(song_cache_safe(server_id)){
        _snwprintf(key,capacity,L"server-%ls",server_id);key[capacity-1]=0;
    }else song_cache_hashed(server_id?server_id:L"",key,capacity);
}
static BOOL song_cache_identity(const WCHAR *config,WCHAR *key,size_t capacity,WCHAR *base,WCHAR *server_id,BOOL *multiplayer) {
    wcscpy(key,L"singleplayer");base[0]=0;server_id[0]=0;if(multiplayer)*multiplayer=FALSE;
    WCHAR networking[32];GetPrivateProfileStringW(L"server",L"networking_enabled",L"true",networking,32,config);
    if(!_wcsicmp(networking,L"false")||!_wcsicmp(networking,L"no")||!wcscmp(networking,L"0"))return TRUE;
    WCHAR timeout_value[64],*timeout_end;GetPrivateProfileStringW(L"server",L"timeout_seconds",L"5",timeout_value,64,config);
    double seconds=wcstod(timeout_value,&timeout_end);while(*timeout_end==' '||*timeout_end=='\t')timeout_end++;
    if(*timeout_end||!(seconds>0&&seconds<=60))return TRUE;
    song_timeout=(DWORD)(seconds*1000);
    HINTERNET session=WinHttpOpen(L"ReRiffSongSync/1",WINHTTP_ACCESS_TYPE_NO_PROXY,WINHTTP_NO_PROXY_NAME,WINHTTP_NO_PROXY_BYPASS,0);
    if(!session)return TRUE;
    if(session)WinHttpSetTimeouts(session,song_timeout,song_timeout,song_timeout,song_timeout);
    WCHAR external[CAP],fallback[CAP],only[32];
    GetPrivateProfileStringW(L"server",L"external_url",L"",external,CAP,config);
    GetPrivateProfileStringW(L"server",L"fallback_url",L"",fallback,CAP,config);
    GetPrivateProfileStringW(L"server",L"external_only",L"false",only,32,config);
    BOOL external_only=!_wcsicmp(only,L"true")||!wcscmp(only,L"1")||!_wcsicmp(only,L"yes");
    WCHAR candidates[2][CAP];wcscpy(candidates[0],external);wcscpy(candidates[1],external_only?L"":fallback);
    for(int i=0;i<2;i++){
        size_t n=wcslen(candidates[i]);while(n&&candidates[i][n-1]=='/')candidates[i][--n]=0;
        if(!n)continue;
        WCHAR id[256]={0};
        if(song_request(session,candidates[i],NULL,id,256)){
            wcscpy(base,candidates[i]);wcscpy(server_id,id);if(multiplayer)*multiplayer=TRUE;song_cache_key_for(id[0]?id:candidates[i],key,capacity);break;
        }
    }
    WinHttpCloseHandle(session);
    return TRUE;
}


/* Per-song job for the parallel hashing pass. path/song_id/title/artist point
 * into the cache.bin buffer (NUL-terminated UTF-8), which stays alive until the
 * body is built, so a CAP-sized wide path is not duplicated per job. key and
 * identity come from the single Phase-A open; hex is filled from the persistent
 * cache on a hit, or by a worker thread on a miss. */
typedef struct {
    const char *path;    /* field 0 minus the "hst:" prefix */
    const char *song_id; /* field 1 */
    const char *title;   /* field 2 */
    const char *artist;  /* field 3 */
    BYTE key[32];
    BY_HANDLE_FILE_INFORMATION identity;
    BOOL cacheable;      /* identity + path key valid; eligible for the sidecar */
    BOOL miss;           /* not a Phase-A cache hit; needs hashing and a read count */
    BOOL done;           /* hex is valid (hit or hashed); FALSE means the song was skipped */
    char hex[65];
} SongJob;
typedef struct {
    SongJob *jobs;
    volatile LONG next;
    LONG count;
} SongHashBatch;
static volatile LONG song_sync_cancel;
static DWORD song_hash_workers_for(LONG misses, DWORD cpus) {
    if (misses <= 0) return 0;
    DWORD workers = cpus ? cpus : 1;
    if (workers > 4) workers = 4;
    if ((LONG)workers > misses) workers = (DWORD)misses;
    return workers;
}
/* Each worker owns its HCRYPTPROV: CryptHashData is not safe to share across
 * threads, and CRYPT_VERIFYCONTEXT acquisition is cheap. Phase A keeps the
 * shared provider for path keys single-threaded; Phase C stores single-threaded. */
static DWORD WINAPI song_hash_worker(void *arg) {
    SongHashBatch *batch=(SongHashBatch*)arg;
    HCRYPTPROV provider=0;
    CryptAcquireContextW(&provider,NULL,NULL,PROV_RSA_AES,CRYPT_VERIFYCONTEXT);
    BYTE *heap_block=(BYTE*)malloc(262144);
    BYTE fallback_block[65536];
    BYTE *block=heap_block?heap_block:fallback_block;
    DWORD block_size=heap_block?262144:(DWORD)sizeof(fallback_block);
    WCHAR name[CAP];
    for(;;){
        if(InterlockedCompareExchange(&song_sync_cancel,0,0))break;
        LONG i=InterlockedIncrement(&batch->next)-1;
        if(i>=batch->count)break;
        SongJob *job=batch->jobs+i;
        if(job->done)continue;
        if(!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,job->path,-1,name,CAP))continue;
        HANDLE file=CreateFileW(name,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL|FILE_FLAG_SEQUENTIAL_SCAN,NULL);
        if(file==INVALID_HANDLE_VALUE)continue;
        BYTE digest[32];DWORD count=0,size=sizeof(digest);
        LARGE_INTEGER before_size,after_size;FILETIME before_time,after_time;
        HCRYPTHASH hash=0;BOOL ok=FALSE;
        if(provider&&GetFileSizeEx(file,&before_size)&&GetFileTime(file,NULL,NULL,&before_time)
           &&CryptCreateHash(provider,CALG_SHA_256,0,0,&hash)){
            BOOL reading=TRUE;
            for(;;){
                if(InterlockedCompareExchange(&song_sync_cancel,0,0)){reading=FALSE;break;}
                if(!ReadFile(file,block,block_size,&count,NULL)){reading=FALSE;break;}
                if(!count)break;
                if(!CryptHashData(hash,block,count,0)){reading=FALSE;break;}
            }
            if(reading&&GetFileSizeEx(file,&after_size)&&GetFileTime(file,NULL,NULL,&after_time)
               &&before_size.QuadPart==after_size.QuadPart&&!CompareFileTime(&before_time,&after_time)
               &&CryptGetHashParam(hash,HP_HASHVAL,digest,&size,0)){
                for(int k=0;k<32;k++)snprintf(job->hex+2*k,3,"%02x",digest[k]);
                ok=TRUE;
            }
        }
        if(hash)CryptDestroyHash(hash);
        CloseHandle(file);
        if(ok)job->done=TRUE;
    }
    free(heap_block);
    if(provider)CryptReleaseContext(provider,0);
    return 0;
}
static void song_hash_misses(SongJob *jobs,LONG total,LONG misses){
    if(misses<=0)return;
    SYSTEM_INFO info;GetSystemInfo(&info);
    DWORD workers=song_hash_workers_for(misses,info.dwNumberOfProcessors);
    SongHashBatch batch={jobs,0,total};
    HANDLE *threads=(HANDLE*)malloc(sizeof(HANDLE)*workers);
    if(!threads){song_hash_worker(&batch);return;}
    DWORD started=0;
    for(DWORD t=0;t<workers;t++){
        threads[t]=CreateThread(NULL,0,song_hash_worker,&batch,0,NULL);
        if(!threads[t]){song_hash_worker(&batch);break;}
        started++;
    }
    for(DWORD t=0;t<started;t++)WaitForSingleObject(threads[t],INFINITE);
    for(DWORD t=0;t<started;t++)CloseHandle(threads[t]);
    free(threads);
}

static BOOL song_sync_config_ok(const WCHAR *config) {
    WCHAR networking[32];
    GetPrivateProfileStringW(L"server",L"networking_enabled",L"true",networking,32,config);
    if(!_wcsicmp(networking,L"false")||!_wcsicmp(networking,L"no")||!wcscmp(networking,L"0"))return FALSE;
    WCHAR timeout_value[64],*timeout_end;
    GetPrivateProfileStringW(L"server",L"timeout_seconds",L"5",timeout_value,64,config);
    double seconds=wcstod(timeout_value,&timeout_end);
    while(*timeout_end==' '||*timeout_end=='\t')timeout_end++;
    if(*timeout_end||!(seconds>0&&seconds<=60))return FALSE;
    song_timeout=(DWORD)(seconds*1000);
    return TRUE;
}
static void sync_cached_songs_snapshot(const WCHAR *config,const WCHAR *selected,char *cache,DWORD size,const WCHAR *appdata) {
    DWORD header[4];memcpy(header,cache,16);
    if(header[0]!=1128350512||header[1]!=19||header[3]!=18||header[2]>10000){free(cache);return;}
    ULONGLONG sync_started=GetTickCount64();
    WCHAR sidecar[CAP];_snwprintf(sidecar,CAP,L"%ls\\Octane\\DAT\\ReRiff-song-hashes.bin",appdata);sidecar[CAP-1]=0;
    SongJob *jobs=(SongJob*)calloc(header[2]?header[2]:1,sizeof(SongJob));
    if(!jobs){free(cache);return;}
    song_hash_load(sidecar);
    SongBuffer body={0};song_append(&body,"{\"songs\":[");
    char *cursor=cache+16,*end=cache+size;unsigned registered=0,skipped=0;BOOL valid=TRUE;
    LONG njobs=0,misses=0;
    /* Phase A (single-threaded): parse cache.bin in order, open each song once
     * to derive its path key and file identity, and resolve persistent-cache
     * hits. Misses are queued for the worker threads; hits fill hex up front. */
    for(DWORD i=0;i<header[2]&&valid;i++){
        const char *fields[7];
        for(int j=0;j<7;j++){
            fields[j]=cursor;char *zero=(char*)memchr(cursor,0,(size_t)(end-cursor));
            if(!zero){valid=FALSE;break;}cursor=zero+1;
        }
        if(!valid||end-cursor<29){valid=FALSE;break;}cursor+=29;
        if(strncmp(fields[0],"hst:",4))continue; /* Bundled tracks have fixed shared IDs. */
        SongJob *job=jobs+njobs;
        job->path=fields[0]+4;job->song_id=fields[1];job->title=fields[2];job->artist=fields[3];
        WCHAR name[CAP];
        if(!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,job->path,-1,name,CAP)){skipped++;continue;}
        HANDLE file=CreateFileW(name,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL|FILE_FLAG_SEQUENTIAL_SCAN,NULL);
        if(file==INVALID_HANDLE_VALUE){skipped++;continue;}
        job->cacheable=GetFileInformationByHandle(file,&job->identity)&&song_path_key(name,job->key);
        if(job->cacheable&&song_hash_cached(job->key,&job->identity,job->hex))job->done=TRUE;
        else{job->miss=TRUE;misses++;}
        CloseHandle(file);njobs++;
    }
    /* Phase B (parallel): workers hash the misses on independent providers. */
    song_hash_misses(jobs,njobs,misses);
    BOOL cancelled=InterlockedCompareExchange(&song_sync_cancel,0,0)!=0;
    /* Phase C (single-threaded): store new entries, count reads and build the
     * JSON body in cache.bin order, exactly as the old single-pass loop did.
     * Persist completed hashes even when cancelled so partial progress is kept. */
    for(LONG j=0;j<njobs;j++){
        SongJob *job=jobs+j;
        if(job->miss&&job->done)song_hash_reads++;
        if(!job->done){skipped++;continue;}
        if(job->miss&&job->cacheable)song_hash_store(job->key,&job->identity,job->hex);
        if(cancelled)continue;
        if(registered++)song_append(&body,",");
        song_append(&body,"{\"song_id\":");song_json(&body,job->song_id);
        song_append(&body,",\"sha256\":");song_json(&body,job->hex);
        song_append(&body,",\"title\":");song_json(&body,job->title);
        song_append(&body,",\"artist\":");song_json(&body,job->artist);song_append(&body,"}");
    }
    song_append(&body,"]}");valid=valid&&cursor==end&&!body.failed;
    free(jobs);
    free(cache);
    song_hash_save();
    song_crypto_release();
    WCHAR timing[256];_snwprintf(timing,256,L"Timing: song hashing %llu ms; reused=%u read=%u",(unsigned long long)(GetTickCount64()-sync_started),song_hash_hits,song_hash_reads);log_message(timing);
    if(cancelled){
        log_message(L"Song identity sync: cancelled before registration; hashed entries saved.");
    }else if(valid&&registered){
        /* Keep one WinHTTP session through probe and registration, allowing
         * connection/TLS reuse without caching server health or skipping the
         * identity handshake. */
        HINTERNET session=WinHttpOpen(L"ReRiffSongSync/1",WINHTTP_ACCESS_TYPE_NO_PROXY,WINHTTP_NO_PROXY_NAME,WINHTTP_NO_PROXY_BYPASS,0);
        if(session)WinHttpSetTimeouts(session,song_timeout,song_timeout,song_timeout,song_timeout);
        WCHAR base[CAP],only[32];
        if(selected&&*selected){wcscpy(base,selected);base[CAP-1]=0;}
        else{
            GetPrivateProfileStringW(L"server",L"external_url",L"",base,CAP,config);
            GetPrivateProfileStringW(L"server",L"external_only",L"false",only,32,config);
            BOOL externalOnly=!_wcsicmp(only,L"true")||!wcscmp(only,L"1")||!_wcsicmp(only,L"yes");
            size_t m=wcslen(base);while(m&&base[m-1]=='/')base[--m]=0;
            if(!m||!song_request(session,base,NULL,NULL,0)){
                if(externalOnly)base[0]=0;
                else GetPrivateProfileStringW(L"server",L"fallback_url",L"",base,CAP,config);
            }
        }
        size_t n=wcslen(base);while(n&&base[n-1]=='/')base[--n]=0;
        BOOL ok=n&&song_request(session,base,body.data,NULL,0);
        WCHAR note[256];_snwprintf(note,256,L"Song identity sync: %ls; files=%u unavailable=%u",ok?L"registered":L"unavailable",registered,skipped);
        log_message(note);
        if(session)WinHttpCloseHandle(session);
    }else if(!valid)log_message(L"Song identity sync: unsupported or malformed cache; no registration sent.");
    free(body.data);
    _snwprintf(timing,256,L"Timing: song sync total %llu ms",(unsigned long long)(GetTickCount64()-sync_started));log_message(timing);
    free(song_hash_entries);song_hash_entries=NULL;free(song_hash_index);song_hash_index=NULL;song_hash_count=0;
}
static void sync_cached_songs(const WCHAR *config,const WCHAR *selected) {
    if(!song_sync_config_ok(config))return;
    WCHAR cachepath[CAP],appdata[MAX_PATH];
    if(FAILED(SHGetFolderPathW(NULL,CSIDL_APPDATA,NULL,SHGFP_TYPE_CURRENT,appdata)))return;
    _snwprintf(cachepath,CAP,L"%ls\\Octane\\DAT\\cache.bin",appdata);cachepath[CAP-1]=0;
    char *cache=NULL;DWORD size=0;
    if(!song_cache_read(cachepath,&cache,&size))return;
    InterlockedExchange(&song_sync_cancel,0);
    sync_cached_songs_snapshot(config,selected,cache,size,appdata);
}
typedef struct {
    WCHAR config[CAP];
    WCHAR selected[CAP];
    WCHAR appdata[MAX_PATH];
    char *cache;
    DWORD size;
} SongSyncAsync;
static DWORD WINAPI song_sync_async_proc(void *arg) {
    SongSyncAsync *task=(SongSyncAsync*)arg;
    sync_cached_songs_snapshot(task->config,task->selected[0]?task->selected:NULL,task->cache,task->size,task->appdata);
    free(task);
    return 0;
}
static HANDLE sync_cached_songs_async(const WCHAR *config,const WCHAR *selected) {
    if(!song_sync_config_ok(config))return NULL;
    WCHAR cachepath[CAP],appdata[MAX_PATH];
    if(FAILED(SHGetFolderPathW(NULL,CSIDL_APPDATA,NULL,SHGFP_TYPE_CURRENT,appdata)))return NULL;
    _snwprintf(cachepath,CAP,L"%ls\\Octane\\DAT\\cache.bin",appdata);cachepath[CAP-1]=0;
    char *cache=NULL;DWORD size=0;
    if(!song_cache_read(cachepath,&cache,&size))return NULL;
    SongSyncAsync *task=(SongSyncAsync*)calloc(1,sizeof(SongSyncAsync));
    if(!task){
        InterlockedExchange(&song_sync_cancel,0);
        sync_cached_songs_snapshot(config,selected,cache,size,appdata);
        return NULL;
    }
    wcsncpy(task->config,config,CAP-1);task->config[CAP-1]=0;
    if(selected&&*selected){wcsncpy(task->selected,selected,CAP-1);task->selected[CAP-1]=0;}
    wcsncpy(task->appdata,appdata,MAX_PATH-1);task->appdata[MAX_PATH-1]=0;
    task->cache=cache;task->size=size;
    InterlockedExchange(&song_sync_cancel,0);
    HANDLE thread=CreateThread(NULL,0,song_sync_async_proc,task,0,NULL);
    if(!thread){
        song_sync_async_proc(task);
        return NULL;
    }
    return thread;
}
static void sync_cached_songs_finish(HANDLE thread,BOOL cancel) {
    if(!thread)return;
    if(cancel)InterlockedExchange(&song_sync_cancel,1);
    WaitForSingleObject(thread,INFINITE);
    CloseHandle(thread);
    InterlockedExchange(&song_sync_cancel,0);
}
