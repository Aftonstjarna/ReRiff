#ifndef RERIFF_GRAPHICS_SETTINGS_H
#define RERIFF_GRAPHICS_SETTINGS_H
#define RR_FPS_VSYNC (-1)
#define RR_FPS_UNLOCKED 0
#define RR_FPS_MIN 30
#define RR_FPS_MAX 1000
/* -1 means no override: retain the original game's saved display mode. */
static inline int rr_fullscreen_mode(const WCHAR *file){
    WCHAR value[16];GetPrivateProfileStringW(L"graphics",L"fullscreen",L"",value,16,file);
    if(*value){if(!wcscmp(value,L"0"))return 0;if(!wcscmp(value,L"1"))return 1;if(!wcscmp(value,L"2"))return 2;return -1;}
    GetPrivateProfileStringW(L"graphics",L"borderless",L"false",value,16,file);
    if(!_wcsicmp(value,L"true")||!wcscmp(value,L"1")||!_wcsicmp(value,L"yes"))return 1;
    GetPrivateProfileStringW(L"graphics",L"exclusive_fullscreen",L"",value,16,file);
    if(!*value)return -1;
    return !_wcsicmp(value,L"true")||!wcscmp(value,L"1")||!_wcsicmp(value,L"yes")?2:0;
}
static inline BOOL rr_save_fullscreen_mode(const WCHAR *file,int mode){
    if(mode < -1||mode>2)return FALSE;
    return WritePrivateProfileStringW(L"graphics",L"fullscreen",mode<0?NULL:mode==0?L"0":mode==1?L"1":L"2",file)
        &&WritePrivateProfileStringW(L"graphics",L"borderless",NULL,file)
        &&WritePrivateProfileStringW(L"graphics",L"exclusive_fullscreen",NULL,file);
}
static inline int rr_framerate_limit(const WCHAR *file){
    WCHAR value[32];
    GetPrivateProfileStringW(L"graphics",L"framerate_limit",L"",value,32,file);
    if(*value){
        if(!_wcsicmp(value,L"vsync")||!_wcsicmp(value,L"refresh")||!wcscmp(value,L"-1"))
            return RR_FPS_VSYNC;
        if(!_wcsicmp(value,L"unlocked")||!wcscmp(value,L"0"))
            return RR_FPS_UNLOCKED;
        WCHAR *end=NULL;
        long parsed=wcstol(value,&end,10);
        if(end!=value&&*end==L'\0'&&parsed>0){
            if(parsed<RR_FPS_MIN)parsed=RR_FPS_MIN;
            if(parsed>RR_FPS_MAX)parsed=RR_FPS_MAX;
            return (int)parsed;
        }
        return RR_FPS_VSYNC;
    }
    GetPrivateProfileStringW(L"graphics",L"vsync",L"true",value,32,file);
    if(!_wcsicmp(value,L"false")||!_wcsicmp(value,L"no")||!wcscmp(value,L"0"))
        return RR_FPS_UNLOCKED;
    return RR_FPS_VSYNC;
}
static inline BOOL rr_save_framerate_limit(const WCHAR *file,int limit){
    WCHAR buf[16];
    if(limit<0)wcscpy(buf,L"vsync");
    else if(limit==0)wcscpy(buf,L"unlocked");
    else{
        if(limit<RR_FPS_MIN)limit=RR_FPS_MIN;
        if(limit>RR_FPS_MAX)limit=RR_FPS_MAX;
        _snwprintf(buf,16,L"%d",limit);
    }
    return WritePrivateProfileStringW(L"graphics",L"framerate_limit",buf,file)
        &&WritePrivateProfileStringW(L"graphics",L"vsync",NULL,file);
}
#endif
