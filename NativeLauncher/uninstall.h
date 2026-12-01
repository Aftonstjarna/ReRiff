/* Uninstall uses the same verified planner shipped with the installer. */
static BOOL uninstall_action(void){
    WCHAR tool[CAP],result[CAP],staging[CAP],work[CAP],command[CAP];
    if(!rr_staging_root(staging,CAP)||!rr_create_unique_dir(staging,L"uninstall",work,CAP))return FALSE;
    _snwprintf(result,CAP,L"%ls\\result.ini",work);result[CAP-1]=0;
    if(is_wine()){
        WCHAR host_tool[CAP],host_game[CAP],host_result[CAP],system[CAP],start[CAP];path(tool,L"localserver\\ReRiff-ClientHost");
        if(GetFileAttributesW(tool)==INVALID_FILE_ATTRIBUTES){rr_remove_tree(work);wcscpy(message,L"The native uninstaller is missing. Reinstall the complete client package.");return FALSE;}
        path(tool,L"localserver\\linux-runtime.sh");
        if(!update_host_path(tool,host_tool)||!update_host_path(folder,host_game)||!update_host_path(result,host_result)){rr_remove_tree(work);return FALSE;}
        GetSystemDirectoryW(system,CAP);
        _snwprintf(start,CAP,L"%ls\\start.exe",system);start[CAP-1]=0;
        const WCHAR *tokens[]={start,L"/wait",L"/unix",L"/bin/sh",host_tool,L"uninstall",L"--game-dir",host_game,L"--result",host_result};
        if(!rr_cmd_build(command,CAP,tokens,10)){rr_remove_tree(work);wcscpy(message,L"The uninstall command is too long.");return FALSE;}
    }else{
        path(tool,L"localserver\\language-host\\ReRiff-Patcher.exe");
        if(GetFileAttributesW(tool)==INVALID_FILE_ATTRIBUTES){rr_remove_tree(work);wcscpy(message,L"The uninstaller is missing. Install the complete client package.");return FALSE;}
        const WCHAR *tokens[]={tool,L"--uninstall",L"--game-dir",folder,L"--result",result};
        if(!rr_cmd_build(command,CAP,tokens,6)){rr_remove_tree(work);wcscpy(message,L"The uninstall command is too long.");return FALSE;}
    }
    PROCESS_INFORMATION process;if(!spawn(command,TRUE,&process)){rr_remove_tree(work);wcscpy(message,L"Could not start uninstall.");return FALSE;}
    CloseHandle(process.hThread);ULONGLONG deadline=GetTickCount64()+120000;
    while(GetFileAttributesW(result)==INVALID_FILE_ATTRIBUTES&&GetTickCount64()<deadline){
        if(!is_wine()&&WaitForSingleObject(process.hProcess,100)==WAIT_OBJECT_0)break;
        Sleep(100);
    }
    CloseHandle(process.hProcess);
    WCHAR ok[16];GetPrivateProfileStringW(L"result",L"ok",L"false",ok,16,result);
    GetPrivateProfileStringW(L"result",L"message",L"Uninstall did not report completion. Check the retained localserver folder.",message,1024,result);
    rr_remove_tree(work);return !wcscmp(ok,L"true");
}
