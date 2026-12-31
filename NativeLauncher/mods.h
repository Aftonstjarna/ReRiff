/* Launcher Mods page: one entry per mod folder. Enabled mods are top-level
 * folders under <game>\mods; disabled mods live in <game>\mods\.disabled, which
 * the game skips. Checkboxes only record intent: folders are moved when the
 * user clicks Apply, never on tab open or game launch. */
#ifndef RERIFF_LAUNCHER_MODS_H
#define RERIFF_LAUNCHER_MODS_H
#include <stdlib.h>
static void checkbox_help(HWND,const WCHAR *);

#define MODS_MAX 512
typedef struct { WCHAR name[256]; BOOL enabled; } ModEntry;
static ModEntry mods_entries[MODS_MAX];
static unsigned mods_entry_count;
static HWND mods_list,mods_apply_button,mods_delete_button;

/* Multi-select list: Ctrl+A selects every row. Ctrl+click toggling and
 * Shift+click range selection are native ListView behaviour once LVS_SINGLESEL
 * is removed, so only the select-all shortcut needs a subclass. */
static WNDPROC mods_list_old_proc;
static LRESULT CALLBACK mods_list_proc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp){
    if(msg==WM_KEYDOWN&&wp=='A'&&(GetKeyState(VK_CONTROL)&0x8000)){
        ListView_SetItemState(hwnd,-1,LVIS_SELECTED,LVIS_SELECTED);
        return 0;
    }
    return CallWindowProcW(mods_list_old_proc,hwnd,msg,wp,lp);
}

static void mods_root(WCHAR *out){
    _snwprintf(out,CAP,L"%ls\\mods",folder);
    out[CAP-1]=0;
}

/* A folder is a real mod when it carries any recognised marker. Reparse points
 * are never treated as mods and are never moved. */
static BOOL mods_is_real_mod(const WCHAR *dir,const WCHAR *name){
    WCHAR assets[CAP],dat[CAP],zip[CAP],livery[CAP],origin[CAP];
    _snwprintf(assets,CAP,L"%ls\\%ls\\assets",dir,name);
    _snwprintf(dat,CAP,L"%ls\\%ls\\vfs.dat",dir,name);
    _snwprintf(zip,CAP,L"%ls\\%ls\\vfs.zip",dir,name);
    _snwprintf(livery,CAP,L"%ls\\%ls\\livery-maker.json",dir,name);
    _snwprintf(origin,CAP,L"%ls\\%ls\\origin.txt",dir,name);
    assets[CAP-1]=dat[CAP-1]=zip[CAP-1]=livery[CAP-1]=origin[CAP-1]=0;
    if(rr_is_safe_directory(assets))return TRUE;
    if(rr_is_safe_regular_file(dat)&&rr_is_safe_regular_file(zip))return TRUE;
    if(rr_is_safe_regular_file(livery))return TRUE;
    if(rr_is_safe_regular_file(origin))return TRUE;
    return FALSE;
}

/* Append real, non-hidden, non-reparse subfolders of dir to the entry list. */
static void mods_scan(const WCHAR *dir,BOOL enabled){
    WCHAR pattern[CAP];
    _snwprintf(pattern,CAP,L"%ls\\*",dir);
    pattern[CAP-1]=0;
    WIN32_FIND_DATAW data;
    HANDLE list=FindFirstFileW(pattern,&data);
    if(list==INVALID_HANDLE_VALUE)return;
    do{
        if(data.cFileName[0]==L'.')continue;
        if(!(data.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY))continue;
        if(data.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT)continue;
        if(!mods_is_real_mod(dir,data.cFileName))continue;
        if(mods_entry_count>=MODS_MAX)break;
        _snwprintf(mods_entries[mods_entry_count].name,256,L"%ls",data.cFileName);
        mods_entries[mods_entry_count].name[255]=0;
        mods_entries[mods_entry_count].enabled=enabled;
        mods_entry_count++;
    }while(FindNextFileW(list,&data));
    FindClose(list);
}

static int mods_compare(const void *a,const void *b){
    const ModEntry *x=(const ModEntry *)a,*y=(const ModEntry *)b;
    return _wcsicmp(x->name,y->name);
}

static void mods_reload(void){
    if(!mods_list)return;
    WCHAR root[CAP],disabled[CAP];
    mods_root(root);
    _snwprintf(disabled,CAP,L"%ls\\.disabled",root);
    disabled[CAP-1]=0;
    mods_entry_count=0;
    mods_scan(root,TRUE);
    mods_scan(disabled,FALSE);
    qsort(mods_entries,mods_entry_count,sizeof(ModEntry),mods_compare);
    SendMessageW(mods_list,WM_SETREDRAW,FALSE,0);
    ListView_DeleteAllItems(mods_list);
    for(unsigned i=0;i<mods_entry_count;i++){
        LVITEMW item;ZeroMemory(&item,sizeof(item));
        item.mask=LVIF_TEXT;
        item.pszText=mods_entries[i].name;
        item.iItem=(int)i;
        ListView_InsertItem(mods_list,&item);
        ListView_SetCheckState(mods_list,(int)i,mods_entries[i].enabled);
    }
    SendMessageW(mods_list,WM_SETREDRAW,TRUE,0);
    InvalidateRect(mods_list,NULL,TRUE);
}

static void mods_create(void){
    mods_list=control(WC_LISTVIEWW,L"",WS_TABSTOP|LVS_REPORT|LVS_SHOWSELALWAYS|LVS_NOCOLUMNHEADER|LVS_NOSORTHEADER|WS_VSCROLL,22,22,600,256,0);
    mods_list_old_proc=(WNDPROC)SetWindowLongPtrW(mods_list,GWLP_WNDPROC,(LONG_PTR)mods_list_proc);
    ListView_SetExtendedListViewStyle(mods_list,LVS_EX_CHECKBOXES|LVS_EX_FULLROWSELECT|LVS_EX_DOUBLEBUFFER);
    LVCOLUMNW column;ZeroMemory(&column,sizeof(column));column.mask=LVCF_WIDTH;column.cx=560;ListView_InsertColumn(mods_list,0,&column);
    mods_apply_button=control(L"BUTTON",L"Apply",WS_TABSTOP,22,282,120,28,MODS_APPLY);
    checkbox_help(mods_apply_button,L"Enable or disable the selected mods by moving their folders. Enabled mods load on the next game start.");
    mods_delete_button=control(L"BUTTON",L"Delete",WS_TABSTOP,150,282,120,28,MODS_DELETE);
    checkbox_help(mods_delete_button,L"Delete the selected mod from this computer.");
    restart_note(L"Restart required",280,286,330);
    mods_reload();
}

/* Move each changed folder between mods\ and mods\.disabled\. The .disabled
 * folder, car-slots.ini, .car-slots.lock and cache files are never touched. */
static BOOL mods_apply(void){
    WCHAR root[CAP],disabled[CAP];
    mods_root(root);
    _snwprintf(disabled,CAP,L"%ls\\.disabled",root);
    disabled[CAP-1]=0;
    BOOL any_disabled=FALSE;
    for(unsigned i=0;i<mods_entry_count;i++){
        if(!ListView_GetCheckState(mods_list,(int)i)){any_disabled=TRUE;break;}
    }
    if(any_disabled&&GetFileAttributesW(disabled)==INVALID_FILE_ATTRIBUTES){
        if(!CreateDirectoryW(disabled,NULL)){
            SetWindowTextW(status,L"Could not create the disabled-mods folder.");
            return FALSE;
        }
    }
    int moves=0,done=0;
    for(unsigned i=0;i<mods_entry_count;i++)if(ListView_GetCheckState(mods_list,(int)i)!=mods_entries[i].enabled)moves++;
    BOOL ok=TRUE;
    for(unsigned i=0;i<mods_entry_count;i++){
        BOOL checked=ListView_GetCheckState(mods_list,(int)i);
        if(checked==mods_entries[i].enabled)continue;
        WCHAR from[CAP],to[CAP];
        if(checked){
            _snwprintf(from,CAP,L"%ls\\.disabled\\%ls",root,mods_entries[i].name);
            _snwprintf(to,CAP,L"%ls\\%ls",root,mods_entries[i].name);
        }else{
            _snwprintf(from,CAP,L"%ls\\%ls",root,mods_entries[i].name);
            _snwprintf(to,CAP,L"%ls\\.disabled\\%ls",root,mods_entries[i].name);
        }
        if(!rr_is_safe_directory(from)||!MoveFileExW(from,to,MOVEFILE_WRITE_THROUGH)){ok=FALSE;break;}
        done++;progress_set_bar(launcher_progress,moves?done*100/moves:100);
    }
    progress_set_bar(launcher_progress,0);
    if(ok){
        mods_reload();
        begin(MOD_COMPOSE);
    }else{
        SetWindowTextW(status,L"Could not apply every mod change. Some mods were left in place.");
    }
    return ok;
}

/* Delete every selected mod folder. Only a listed mod folder is ever removed;
 * the .disabled container, car-slots.ini, the lock file and cache files are
 * never targets. */
static void mods_delete(void){
    WCHAR root[CAP];mods_root(root);
    int selected=0;
    for(unsigned i=0;i<mods_entry_count;i++)if(ListView_GetItemState(mods_list,(int)i,LVIS_SELECTED)&LVIS_SELECTED)selected++;
    if(!selected){SetWindowTextW(status,L"Select one or more mods to delete.");return;}
    WCHAR question[CAP];
    _snwprintf(question,CAP,L"Delete %d selected mod%s? Their files will be removed from this computer.",selected,selected==1?L"":L"s");
    question[CAP-1]=0;
    if(launcher_prompt(window,question,L"Delete mods",MB_YESNO|MB_ICONWARNING|MB_DEFBUTTON2)!=IDYES)return;
    BOOL ok=TRUE;
    for(unsigned i=0;i<mods_entry_count;i++){
        if(!(ListView_GetItemState(mods_list,(int)i,LVIS_SELECTED)&LVIS_SELECTED))continue;
        WCHAR from[CAP];
        if(mods_entries[i].enabled)_snwprintf(from,CAP,L"%ls\\%ls",root,mods_entries[i].name);
        else _snwprintf(from,CAP,L"%ls\\.disabled\\%ls",root,mods_entries[i].name);
        from[CAP-1]=0;
        if(!rr_is_safe_directory(from)){ok=FALSE;continue;}
        rr_remove_tree(from);
        if(GetFileAttributesW(from)!=INVALID_FILE_ATTRIBUTES)ok=FALSE;
    }
    SetWindowTextW(status,ok?L"Selected mods deleted.":L"Could not delete every selected mod.");
    mods_reload();
}

/* Run the managed mod-composition host (decompress + compose + hash) so the
 * injected client reuses the rebuilt caches instead of recomposing at launch.
 * Progress is polled from the host's --progress file onto launcher_progress. */
static BOOL mod_compose(void){
    WCHAR tool[CAP],result[CAP],staging[CAP],work[CAP],command[CAP],progress[CAP];
    if(!rr_staging_root(staging,CAP)||!rr_create_unique_dir(staging,L"mods",work,CAP))return FALSE;
    _snwprintf(result,CAP,L"%ls\\result.ini",work);result[CAP-1]=0;
    _snwprintf(progress,CAP,L"%ls\\progress.txt",work);progress[CAP-1]=0;
    if(is_wine()){
        WCHAR host_tool[CAP],host_game[CAP],host_result[CAP],host_progress[CAP],system[CAP],start[CAP];
        path(tool,L"localserver\\linux-runtime.sh");
        if(GetFileAttributesW(tool)==INVALID_FILE_ATTRIBUTES){rr_remove_tree(work);wcscpy(message,L"The mod composer is missing. Install the complete client package.");return FALSE;}
        if(!update_host_path(tool,host_tool)||!update_host_path(folder,host_game)||!update_host_path(result,host_result)||!update_host_path(progress,host_progress)){rr_remove_tree(work);return FALSE;}
        GetSystemDirectoryW(system,CAP);
        _snwprintf(start,CAP,L"%ls\\start.exe",system);start[CAP-1]=0;
        const WCHAR *tokens[]={start,L"/wait",L"/unix",L"/bin/sh",host_tool,L"mod-compose",L"--game-dir",host_game,L"--result",host_result,L"--progress",host_progress};
        if(!rr_cmd_build(command,CAP,tokens,sizeof(tokens)/sizeof(tokens[0]))){rr_remove_tree(work);wcscpy(message,L"The mod composition command is too long.");return FALSE;}
    }else{
        path(tool,L"localserver\\language-host\\ReRiff-Patcher.exe");
        if(GetFileAttributesW(tool)==INVALID_FILE_ATTRIBUTES){rr_remove_tree(work);wcscpy(message,L"The mod composer is missing. Install the complete client package.");return FALSE;}
        const WCHAR *tokens[]={tool,L"--mod-compose",L"--game-dir",folder,L"--result",result,L"--progress",progress};
        if(!rr_cmd_build(command,CAP,tokens,sizeof(tokens)/sizeof(tokens[0]))){rr_remove_tree(work);wcscpy(message,L"The mod composition command is too long.");return FALSE;}
    }
    PROCESS_INFORMATION process;if(!spawn(command,TRUE,&process)){rr_remove_tree(work);wcscpy(message,L"Could not start mod composition.");return FALSE;}
    log_message(command);
    CloseHandle(process.hThread);CloseHandle(process.hProcess);
    ULONGLONG deadline=GetTickCount64()+120000;int last=-1;
    while(GetFileAttributesW(result)==INVALID_FILE_ATTRIBUTES&&GetTickCount64()<deadline){
        char line[16];DWORD read=0;
        HANDLE pf=CreateFileW(progress,GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,NULL,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
        if(pf!=INVALID_HANDLE_VALUE){ReadFile(pf,line,sizeof(line)-1,&read,NULL);CloseHandle(pf);line[read]=0;int pct=atoi(line);if(pct>last&&pct<=100){last=pct;PostMessageW(window,RERIFF_PROGRESS_EVENT,0,(LPARAM)pct);}}
        Sleep(50);
    }
    {WCHAR note[CAP];_snwprintf(note,CAP,L"Mod compose: %ls (result=%ls, progress=%ls)",GetFileAttributesW(result)!=INVALID_FILE_ATTRIBUTES?L"reported":L"timed out",result,progress);log_message(note);}
    progress_set_bar(launcher_progress,0);
    WCHAR ok[16];GetPrivateProfileStringW(L"result",L"ok",L"false",ok,16,result);
    GetPrivateProfileStringW(L"result",L"message",L"Mod composition did not report completion.",message,1024,result);
    rr_remove_tree(work);return !wcscmp(ok,L"true");
}
#endif
