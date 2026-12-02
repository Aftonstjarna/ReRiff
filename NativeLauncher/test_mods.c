#define wWinMain launcher_main
#include "launcher.c"
#undef wWinMain
#include <stdio.h>
#include <stdlib.h>
#define CHECK(c) do { if(!(c)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#c);exit(1);} } while(0)

static void touch(const WCHAR *path){
    HANDLE file=CreateFileW(path,GENERIC_WRITE,0,NULL,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,NULL);
    CHECK(file!=INVALID_HANDLE_VALUE);CloseHandle(file);
}
static BOOL is_dir(const WCHAR *path){
    DWORD attributes=GetFileAttributesW(path);
    return attributes!=INVALID_FILE_ATTRIBUTES&&(attributes&FILE_ATTRIBUTE_DIRECTORY);
}

int main(void){
    WCHAR previous[CAP],temp[CAP],root[CAP],mods[CAP],p[CAP];
    GetCurrentDirectoryW(CAP,previous);GetTempPathW(CAP,temp);GetTempFileNameW(temp,L"rrm",0,root);DeleteFileW(root);
    CHECK(CreateDirectoryW(root,NULL));CHECK(SetCurrentDirectoryW(root));
    wcscpy(folder,root);path(ini,L"server.ini");
    _snwprintf(mods,CAP,L"%ls\\mods",root);mods[CAP-1]=0;CHECK(CreateDirectoryW(mods,NULL));
    _snwprintf(p,CAP,L"%ls\\.disabled",mods);p[CAP-1]=0;CHECK(CreateDirectoryW(p,NULL));
    /* Enabled mod (assets marker), non-mod folder, and a disabled mod (origin). */
    _snwprintf(p,CAP,L"%ls\\Alpha",mods);p[CAP-1]=0;CHECK(CreateDirectoryW(p,NULL));
    _snwprintf(p,CAP,L"%ls\\Alpha\\assets",mods);p[CAP-1]=0;CHECK(CreateDirectoryW(p,NULL));
    _snwprintf(p,CAP,L"%ls\\NotAMod",mods);p[CAP-1]=0;CHECK(CreateDirectoryW(p,NULL));
    _snwprintf(p,CAP,L"%ls\\.disabled\\Beta",mods);p[CAP-1]=0;CHECK(CreateDirectoryW(p,NULL));
    _snwprintf(p,CAP,L"%ls\\.disabled\\Beta\\origin.txt",mods);p[CAP-1]=0;touch(p);
    /* Ignored non-mod files. */
    _snwprintf(p,CAP,L"%ls\\car-slots.ini",mods);p[CAP-1]=0;touch(p);
    _snwprintf(p,CAP,L"%ls\\.car-slots.lock",mods);p[CAP-1]=0;touch(p);
    _snwprintf(p,CAP,L"%ls\\.reriff-cars-000.dat",mods);p[CAP-1]=0;touch(p);

    WNDCLASSW cls={0};cls.lpfnWndProc=procedure;cls.hInstance=GetModuleHandleW(NULL);cls.lpszClassName=L"ReRiffModsTest";RegisterClassW(&cls);
    busy=TRUE;
    HWND host=CreateWindowW(cls.lpszClassName,L"Mods test",WS_OVERLAPPEDWINDOW,0,0,660,615,NULL,NULL,cls.hInstance,NULL);
    CHECK(host);CHECK(mods_list);CHECK(mods_apply_button);CHECK(mods_delete_button);
    CHECK(SendMessageW(launcher_tabs,TCM_GETITEMCOUNT,0,0)==PAGE_COUNT);
    ShowWindow(host,SW_SHOW);
    SendMessageW(launcher_tabs,TCM_SETCURSEL,PAGE_MODS,0);select_launcher_page();
    CHECK(IsWindowVisible(mods_list));CHECK(IsWindowVisible(mods_apply_button));
    CHECK(IsWindowVisible(external)==FALSE);CHECK(IsWindowVisible(logging_checkbox)==FALSE);
    /* Only the two real mod folders are listed, alphabetical, correct state. */
    CHECK(ListView_GetItemCount(mods_list)==2);
    WCHAR text[256];
    ListView_GetItemText(mods_list,0,0,text,256);CHECK(!wcscmp(text,L"Alpha"));
    ListView_GetItemText(mods_list,1,0,text,256);CHECK(!wcscmp(text,L"Beta"));
    CHECK(ListView_GetCheckState(mods_list,0)==TRUE);
    CHECK(ListView_GetCheckState(mods_list,1)==FALSE);
    /* Multi-select: several rows can be selected at once (Ctrl+click / Shift+click
     * / Ctrl+A), and the select-all subclass is installed. */
    ListView_SetItemState(mods_list,0,LVIS_SELECTED,LVIS_SELECTED);
    ListView_SetItemState(mods_list,1,LVIS_SELECTED,LVIS_SELECTED);
    CHECK(ListView_GetSelectedCount(mods_list)==2);
    ListView_SetItemState(mods_list,-1,0,LVIS_SELECTED);
    CHECK(ListView_GetSelectedCount(mods_list)==0);
    CHECK(mods_list_old_proc!=NULL);
    /* Nothing moved just by opening the tab. */
    CHECK(is_dir(L"mods\\Alpha"));CHECK(is_dir(L"mods\\.disabled\\Beta"));

    /* Uncheck Alpha, check Beta, then Apply. */
    ListView_SetCheckState(mods_list,0,FALSE);
    ListView_SetCheckState(mods_list,1,TRUE);
    busy=FALSE;
    SendMessageW(host,WM_COMMAND,MODS_APPLY,0);
    busy=TRUE;
    /* Apply moves folders synchronously; composition then runs on a worker. */
    CHECK(!is_dir(L"mods\\Alpha"));CHECK(is_dir(L"mods\\.disabled\\Alpha"));
    CHECK(is_dir(L"mods\\Beta"));CHECK(!is_dir(L"mods\\.disabled\\Beta"));
    /* The container and ignored files are untouched. */
    CHECK(is_dir(L"mods\\.disabled"));
    CHECK(is_dir(L"mods\\NotAMod"));
    CHECK(GetFileAttributesW(L"mods\\car-slots.ini")!=INVALID_FILE_ATTRIBUTES);
    CHECK(GetFileAttributesW(L"mods\\.car-slots.lock")!=INVALID_FILE_ATTRIBUTES);
    CHECK(GetFileAttributesW(L"mods\\.reriff-cars-000.dat")!=INVALID_FILE_ATTRIBUTES);

    DestroyWindow(host);
    /* Clean up the tree we built. */
    rr_remove_tree(L"mods");
    DeleteFileW(ini);SetCurrentDirectoryW(previous);RemoveDirectoryW(root);
    puts("PASS: native Mods tab lists real mods only, Apply moves folders, and ignored files are preserved");
    return 0;
}
