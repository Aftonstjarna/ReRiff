/* Native Languages page; component installation shares the installer's host. */
static BOOL language_action(const WCHAR *action){
    WCHAR tool[CAP],result[CAP],staging[CAP],work[CAP],command[CAP];
    if(!rr_staging_root(staging,CAP)||!rr_create_unique_dir(staging,L"language",work,CAP))return FALSE;
    _snwprintf(result,CAP,L"%ls\\result.ini",work);result[CAP-1]=0;
    if(is_wine()){
        WCHAR host_tool[CAP],host_game[CAP],host_result[CAP],system[CAP],start[CAP];path(tool,L"localserver\\linux-runtime.sh");
        if(!update_host_path(tool,host_tool)||!update_host_path(folder,host_game)||!update_host_path(result,host_result)){rr_remove_tree(work);return FALSE;}
        GetSystemDirectoryW(system,CAP);
        _snwprintf(start,CAP,L"%ls\\start.exe",system);start[CAP-1]=0;
        const WCHAR *tokens[]={start,L"/wait",L"/unix",L"/bin/sh",host_tool,L"language-component",action,L"--game-dir",host_game,L"--result",host_result};
        if(!rr_cmd_build(command,CAP,tokens,11)){rr_remove_tree(work);wcscpy(message,L"The language installation command is too long.");return FALSE;}
    }else{
        path(tool,L"localserver\\language-host\\ReRiff-Patcher.exe");
        if(GetFileAttributesW(tool)==INVALID_FILE_ATTRIBUTES){rr_remove_tree(work);wcscpy(message,L"The language installer is missing. Install the complete client package.");return FALSE;}
        const WCHAR *tokens[]={tool,L"--language-component",action,L"--game-dir",folder,L"--result",result};
        if(!rr_cmd_build(command,CAP,tokens,7)){rr_remove_tree(work);wcscpy(message,L"The language installation command is too long.");return FALSE;}
    }
    PROCESS_INFORMATION process;if(!spawn(command,TRUE,&process)){rr_remove_tree(work);wcscpy(message,L"Could not start language installation.");return FALSE;}
    CloseHandle(process.hThread);CloseHandle(process.hProcess);ULONGLONG deadline=GetTickCount64()+600000;
    while(GetFileAttributesW(result)==INVALID_FILE_ATTRIBUTES&&GetTickCount64()<deadline)Sleep(100);
    WCHAR ok[16];GetPrivateProfileStringW(L"result",L"ok",L"false",ok,16,result);
    GetPrivateProfileStringW(L"result",L"message",L"Language installation did not report completion. See logs/ReRiff-languages.log.",message,1024,result);
    rr_remove_tree(work);return !wcscmp(ok,L"true");
}
/* Remove an installed font component: its enabled and disabled mod folders and
 * the install receipt, then clear the [languages] enable flag so the checkbox
 * reflects the removal. The game treats a missing component as not installed. */
static void language_remove(const WCHAR *pack){
    WCHAR path[CAP],key[32];
    _snwprintf(path,CAP,L"%ls\\mods\\noto-%ls-font",folder,pack);path[CAP-1]=0;
    rr_remove_tree(path);
    _snwprintf(path,CAP,L"%ls\\mods\\.disabled\\noto-%ls-font",folder,pack);path[CAP-1]=0;
    rr_remove_tree(path);
    _snwprintf(path,CAP,L"%ls\\localserver\\languages\\%ls.json",folder,pack);path[CAP-1]=0;
    DeleteFileW(path);
    _snwprintf(key,32,L"%ls_enabled",pack);key[31]=0;
    WritePrivateProfileStringW(L"languages",key,L"false",ini);
}
