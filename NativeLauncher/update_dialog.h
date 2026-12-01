/* NativeLauncher/update_dialog.h — modal/owned Win32 popout update window.
 *
 * Mirrors Riff Racer Customs' update panel: it checks for an available update
 * when opened (never auto-installing), lists the release notes, and only
 * downloads/installs on an explicit action. The channel selector and the
 * "Auto-update when skipped" preference stay synced with the main launcher.
 *
 * Thread safety: the dialog's worker threads never touch a control directly.
 * They call check_available_update()/install_available_update() (which already
 * post status/progress through the redirected sinks) and post a heap-owned
 * result back with PostMessageW; the dialog procedure applies it on the UI
 * thread.
 */

/* Control IDs. The launcher owns 101..119; IDCANCEL (2) is the Close button. */
enum { UD_INSTALLED=1, UD_CHANNEL_LABEL=3, UD_CHANNEL=4, UD_AUTO_UPDATE=5,
       UD_STATUS=6, UD_PROGRESS=7, UD_NOTES=8, UD_CHECK_NOW=9, UD_INSTALL=10 };

#define UD_CHECK_MSG   (WM_APP + 120)   /* wp = ok, lp = heap UpdateCandidate* */
#define UD_INSTALL_MSG (WM_APP + 121)   /* wp = ok, lp = heap WCHAR* status    */

static HWND update_dialog_window;
static HWND update_dialog_install, update_dialog_check, update_dialog_close;
static HWND update_dialog_notes, update_dialog_progress, update_dialog_status;
static HWND update_dialog_channel, update_dialog_auto;
static HFONT update_dialog_font;
static UpdateCandidate update_dialog_candidate;
static volatile LONG update_dialog_busy;
/* Unit tests set this to avoid spawning real network workers. */
static BOOL update_dialog_no_worker;

static void update_dialog_apply_candidate(HWND dialog,const UpdateCandidate *candidate,BOOL ok);

static HWND update_dialog_control(HWND parent,const WCHAR *cls,const WCHAR *text,DWORD style,int x,int y,int w,int h,int id){
    HWND handle=CreateWindowExW(0,cls,text,WS_CHILD|WS_VISIBLE|style,x,y,w,h,parent,(HMENU)(INT_PTR)id,GetModuleHandleW(NULL),NULL);
    if(handle&&is_wine()&&!_wcsicmp(cls,L"EDIT")){
        HMODULE theme=LoadLibraryExW(L"uxtheme.dll",NULL,LOAD_LIBRARY_SEARCH_SYSTEM32);
        if(theme){
            typedef HRESULT (WINAPI *ThemeFn)(HWND,LPCWSTR,LPCWSTR);
            ThemeFn set_theme=(ThemeFn)GetProcAddress(theme,"SetWindowTheme");
            if(set_theme)set_theme(handle,L"",L"");
            FreeLibrary(theme);
        }
    }
    if(handle)SendMessageW(handle,WM_SETFONT,(WPARAM)update_dialog_font,TRUE);
    return handle;
}

/* Apply a checked candidate (or a failure) to the dialog controls. Runs on the
 * UI thread only; the worker posts a heap copy instead of calling this. */
static void update_dialog_apply_candidate(HWND dialog,const UpdateCandidate *candidate,BOOL ok){
    (void)dialog;
    InterlockedExchange(&update_dialog_busy,0);
    progress_set_bar(update_dialog_progress,0);
    EnableWindow(update_dialog_check,TRUE);
    EnableWindow(update_dialog_channel,TRUE);
    /* A canceled check reaches here through the worker's result; the Close
     * button was disabled while the check ran and must be restored so the
     * dialog can actually be closed afterward. */
    EnableWindow(update_dialog_close,TRUE);
    SetWindowTextW(update_dialog_install,L"Install update");
    EnableWindow(update_dialog_install,FALSE);
    if(!candidate){
        SetWindowTextW(update_dialog_status,L"Update check failed.");
        SetWindowTextW(update_dialog_notes,L"");
        return;
    }
    update_dialog_candidate=*candidate;
    if(ok&&candidate->available){
        SetWindowTextW(update_dialog_status,candidate->status_text);
        SetWindowTextW(update_dialog_notes,candidate->notes);
        WCHAR label[160];_snwprintf(label,160,L"Install %ls",candidate->version);label[159]=0;
        SetWindowTextW(update_dialog_install,label);
        EnableWindow(update_dialog_install,TRUE);
    }else if(ok){
        SetWindowTextW(update_dialog_status,L"ReRiff is up to date.");
        SetWindowTextW(update_dialog_notes,L"");
    }else if(update_cancelled()){
        SetWindowTextW(update_dialog_status,L"Update canceled.");
        SetWindowTextW(update_dialog_notes,L"");
    }else{
        SetWindowTextW(update_dialog_status,candidate->status_text);
        WCHAR *details=(WCHAR *)HeapAlloc(GetProcessHeap(),HEAP_ZERO_MEMORY,UPDATE_DETAILS_CAP*sizeof(WCHAR));
        if(details){update_details_text(details);SetWindowTextW(update_dialog_notes,details);HeapFree(GetProcessHeap(),0,details);}
        else SetWindowTextW(update_dialog_notes,L"");
    }
}

static DWORD WINAPI update_dialog_check_worker(LPVOID parameter){
    HWND dialog=(HWND)parameter;
    UpdateCandidate *candidate=(UpdateCandidate *)HeapAlloc(GetProcessHeap(),HEAP_ZERO_MEMORY,sizeof(UpdateCandidate));
    BOOL ok=candidate?check_available_update(candidate):FALSE;
    if(!candidate||!PostMessageW(dialog,UD_CHECK_MSG,ok,(LPARAM)candidate)){if(candidate)HeapFree(GetProcessHeap(),0,candidate);}
    return 0;
}

static DWORD WINAPI update_dialog_install_worker(LPVOID parameter){
    UpdateCandidate *candidate=(UpdateCandidate *)parameter;
    BOOL ok=install_available_update(candidate);
    WCHAR *status=(WCHAR *)HeapAlloc(GetProcessHeap(),0,(wcslen(message)+1)*sizeof(WCHAR));
    if(status)wcscpy(status,message);
    if(!PostMessageW(update_dialog_window,UD_INSTALL_MSG,ok,(LPARAM)status)){if(status)HeapFree(GetProcessHeap(),0,status);}
    HeapFree(GetProcessHeap(),0,candidate);
    return 0;
}

static void update_dialog_begin_check(void){
    update_clear_cancel();
    InterlockedExchange(&update_dialog_busy,1);
    SetWindowTextW(update_dialog_status,L"Checking published GitHub releases...");
    progress_set_bar(update_dialog_progress,-1);
    EnableWindow(update_dialog_check,FALSE);
    EnableWindow(update_dialog_install,FALSE);
    EnableWindow(update_dialog_channel,FALSE);
    if(update_dialog_no_worker)return;
    HANDLE thread=CreateThread(NULL,4*1024*1024,update_dialog_check_worker,update_dialog_window,STACK_SIZE_PARAM_IS_A_RESERVATION,NULL);
    if(!thread){UpdateCandidate none={0};wcscpy(none.status_text,L"Could not start the update check.");update_dialog_apply_candidate(update_dialog_window,&none,FALSE);}
    else CloseHandle(thread);
}

static void update_dialog_begin_install(void){
    update_clear_cancel();
    InterlockedExchange(&update_dialog_busy,1);
    SetWindowTextW(update_dialog_status,L"Preparing update...");
    progress_set_bar(update_dialog_progress,-1);
    EnableWindow(update_dialog_check,FALSE);
    EnableWindow(update_dialog_install,FALSE);
    EnableWindow(update_dialog_channel,FALSE);
    if(update_dialog_no_worker)return;
    UpdateCandidate *candidate=(UpdateCandidate *)HeapAlloc(GetProcessHeap(),0,sizeof(UpdateCandidate));
    if(!candidate){update_dialog_apply_candidate(update_dialog_window,&update_dialog_candidate,FALSE);return;}
    *candidate=update_dialog_candidate;
    HANDLE thread=CreateThread(NULL,4*1024*1024,update_dialog_install_worker,candidate,STACK_SIZE_PARAM_IS_A_RESERVATION,NULL);
    if(!thread){HeapFree(GetProcessHeap(),0,candidate);update_dialog_apply_candidate(update_dialog_window,&update_dialog_candidate,FALSE);}
    else CloseHandle(thread);
}

/* Sync the dialog's channel selector and auto-update preference with the
 * launcher's shared state and controls. */
static void update_dialog_sync_auto(void){
    BOOL on=launcher_preference(L"auto_update_on_skip");
    SendMessageW(update_dialog_auto,BM_SETCHECK,on?BST_CHECKED:BST_UNCHECKED,0);
    if(auto_update_checkbox)SendMessageW(auto_update_checkbox,BM_SETCHECK,on?BST_CHECKED:BST_UNCHECKED,0);
}

static void update_dialog_channel_changed(void){
    int index=(int)SendMessageW(update_dialog_channel,CB_GETCURSEL,0,0);
    requested_experimental=index==1;
    if(experimental_checkbox)SendMessageW(experimental_checkbox,BM_SETCHECK,requested_experimental?BST_CHECKED:BST_UNCHECKED,0);
    /* Changing the channel re-checks, matching Customs' popout behavior. */
    if(InterlockedCompareExchange(&update_dialog_busy,0,0)==0)update_dialog_begin_check();
}

static void update_dialog_close_or_cancel(HWND hwnd){
    if(InterlockedCompareExchange(&update_dialog_busy,0,0)==1&&!update_handoff){
        /* An in-progress check/download: request cancellation and let the
         * worker report back; the dialog closes on its own after the result. */
        update_request_cancel();
        SetWindowTextW(update_dialog_status,L"Canceling...");
        EnableWindow(update_dialog_close,FALSE);
        return;
    }
    DestroyWindow(hwnd);
}

static LRESULT CALLBACK update_dialog_proc(HWND hwnd,UINT event,WPARAM wp,LPARAM lp){
    if(event==WM_ERASEBKGND){RECT area;GetClientRect(hwnd,&area);FillRect((HDC)wp,&area,GetSysColorBrush(COLOR_BTNFACE));return TRUE;}
    if(event==WM_CTLCOLORSTATIC){
        if((HWND)lp==update_dialog_notes){SetBkColor((HDC)wp,GetSysColor(COLOR_WINDOW));SetTextColor((HDC)wp,GetSysColor(COLOR_WINDOWTEXT));return (LRESULT)GetStockObject(WHITE_BRUSH);}
        SetBkColor((HDC)wp,GetSysColor(COLOR_BTNFACE));return (LRESULT)GetSysColorBrush(COLOR_BTNFACE);
    }
    if(event==WM_CTLCOLORBTN){SetBkColor((HDC)wp,GetSysColor(COLOR_BTNFACE));return (LRESULT)GetSysColorBrush(COLOR_BTNFACE);}
    if(event==WM_CTLCOLOREDIT){if((HWND)lp==update_dialog_notes){SetBkColor((HDC)wp,GetSysColor(COLOR_WINDOW));return (LRESULT)GetStockObject(WHITE_BRUSH);}return DefWindowProcW(hwnd,event,wp,lp);}
    if(event==WM_STATUS){
        if(lp){SetWindowTextW(update_dialog_status,(const WCHAR *)lp);HeapFree(GetProcessHeap(),0,(void *)lp);}
        return 0;
    }
    if(event==RERIFF_PROGRESS_EVENT){progress_set_bar(update_dialog_progress,(int)(INT_PTR)lp);return 0;}
    if(event==WM_COMMAND){
        int id=LOWORD(wp);
        if(id==IDCANCEL){update_dialog_close_or_cancel(hwnd);return 0;}
        if(id==UD_CHECK_NOW&&HIWORD(wp)==BN_CLICKED){update_dialog_begin_check();return 0;}
        if(id==UD_INSTALL&&HIWORD(wp)==BN_CLICKED){update_dialog_begin_install();return 0;}
        if(id==UD_AUTO_UPDATE&&HIWORD(wp)==BN_CLICKED){
            BOOL on=SendMessageW(update_dialog_auto,BM_GETCHECK,0,0)==BST_CHECKED;
            WritePrivateProfileStringW(L"launcher",L"auto_update_on_skip",on?L"true":L"false",ini);
            if(auto_update_checkbox)SendMessageW(auto_update_checkbox,BM_SETCHECK,on?BST_CHECKED:BST_UNCHECKED,0);
            return 0;
        }
        if(id==UD_CHANNEL&&HIWORD(wp)==CBN_SELCHANGE){update_dialog_channel_changed();return 0;}
        return 0;
    }
    if(event==UD_CHECK_MSG){
        UpdateCandidate *candidate=(UpdateCandidate *)lp;
        update_dialog_apply_candidate(hwnd,candidate,(BOOL)wp);
        if(candidate)HeapFree(GetProcessHeap(),0,candidate);
        return 0;
    }
    if(event==UD_INSTALL_MSG){
        BOOL ok=(BOOL)wp;
        WCHAR *status=(WCHAR *)lp;
        InterlockedExchange(&update_dialog_busy,0);
        if(ok&&update_handoff){
            EnableWindow(update_dialog_close,FALSE);
            if(status){SetWindowTextW(update_dialog_status,status);HeapFree(GetProcessHeap(),0,status);}
            else SetWindowTextW(update_dialog_status,L"Installing the verified update. The launcher will reopen automatically.");
            progress_set_bar(update_dialog_progress,-1);
            /* Hand off exactly like the unattended flow: the main window closes
             * itself (lp==2) so the separate updater can apply the update. */
            if(window)PostMessageW(window,WM_COMPLETE,TRUE,2);
            return 0;
        }
        progress_set_bar(update_dialog_progress,0);
        EnableWindow(update_dialog_check,TRUE);
        EnableWindow(update_dialog_channel,TRUE);
        EnableWindow(update_dialog_close,TRUE);
        if(update_cancelled()){
            SetWindowTextW(update_dialog_status,L"Update canceled; the installed version is unchanged.");
            EnableWindow(update_dialog_install,update_dialog_candidate.available);
        }else{
            if(status){SetWindowTextW(update_dialog_status,status);HeapFree(GetProcessHeap(),0,status);}
            else SetWindowTextW(update_dialog_status,L"Update failed; installed files were retained.");
            WCHAR *details=(WCHAR *)HeapAlloc(GetProcessHeap(),HEAP_ZERO_MEMORY,UPDATE_DETAILS_CAP*sizeof(WCHAR));
            if(details){update_details_text(details);SetWindowTextW(update_dialog_notes,details);HeapFree(GetProcessHeap(),0,details);}
            EnableWindow(update_dialog_install,update_dialog_candidate.available);
        }
        return 0;
    }
    if(event==WM_CLOSE){update_dialog_close_or_cancel(hwnd);return 0;}
    if(event==WM_DESTROY){
        update_dialog_window=NULL;
        update_status_sink=NULL;
        update_progress_target=NULL;
        if(update_dialog_font){DeleteObject(update_dialog_font);update_dialog_font=NULL;}
        if(window&&IsWindow(window))EnableWindow(window,TRUE);
        return 0;
    }
    return DefWindowProcW(hwnd,event,wp,lp);
}

/* Create (but do not start a check on) the popout dialog. Returns its HWND. */
static HWND update_dialog_create(void){
    if(update_dialog_window)return update_dialog_window;
    INITCOMMONCONTROLSEX controls={sizeof(controls),ICC_PROGRESS_CLASS};InitCommonControlsEx(&controls);
    WNDCLASSW cls={0};cls.lpfnWndProc=update_dialog_proc;cls.hInstance=GetModuleHandleW(NULL);cls.lpszClassName=L"ReRiffUpdateDialog";
    cls.hCursor=LoadCursorW(NULL,IDC_ARROW);cls.hbrBackground=(HBRUSH)(COLOR_BTNFACE+1);RegisterClassW(&cls);
    RECT bounds={0,0,484,454};AdjustWindowRect(&bounds,WS_CAPTION|WS_SYSMENU,FALSE);
    int width=bounds.right-bounds.left,height=bounds.bottom-bounds.top;
    int x=CW_USEDEFAULT,y=CW_USEDEFAULT;
    if(window&&IsWindow(window)){
        RECT owner;GetWindowRect(window,&owner);
        x=owner.left+((owner.right-owner.left)-width)/2;
        y=owner.top+((owner.bottom-owner.top)-height)/2;
        if(x<0)x=0;if(y<0)y=0;
    }
    HWND dialog=CreateWindowExW(0,cls.lpszClassName,L"ReRiff update",WS_CAPTION|WS_SYSMENU,
        x,y,width,height,window,NULL,cls.hInstance,NULL);
    if(!dialog)return NULL;
    update_dialog_window=dialog;
    update_dialog_font=CreateFontW(-16,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI");
    WCHAR heading[96];_snwprintf(heading,96,L"Installed version: %ls",RERIFF_WIDE_LITERAL(RERIFF_VERSION));heading[95]=0;
    update_dialog_control(dialog,L"STATIC",heading,0,12,12,460,20,UD_INSTALLED);
    update_dialog_control(dialog,L"STATIC",L"Update channel",0,12,40,460,20,UD_CHANNEL_LABEL);
    update_dialog_channel=update_dialog_control(dialog,L"COMBOBOX",L"",CBS_DROPDOWNLIST|WS_VSCROLL|WS_TABSTOP,12,68,460,200,UD_CHANNEL);
    SendMessageW(update_dialog_channel,CB_ADDSTRING,0,(LPARAM)L"Stable \u2014 recommended");
    SendMessageW(update_dialog_channel,CB_ADDSTRING,0,(LPARAM)L"Beta \u2014 opt-in prereleases");
    SendMessageW(update_dialog_channel,CB_SETCURSEL,requested_experimental?1:0,0);
    update_dialog_auto=update_dialog_control(dialog,L"BUTTON",L"Auto-update when skipped",BS_AUTOCHECKBOX|WS_TABSTOP,12,100,460,22,UD_AUTO_UPDATE);
    update_dialog_status=update_dialog_control(dialog,L"STATIC",L"Checking published GitHub releases...",0,12,130,460,34,UD_STATUS);
    update_dialog_progress=update_dialog_control(dialog,PROGRESS_CLASSW,L"",0,12,172,460,18,UD_PROGRESS);
    SendMessageW(update_dialog_progress,PBM_SETRANGE32,0,100);
    update_dialog_notes=update_dialog_control(dialog,L"EDIT",L"",WS_BORDER|WS_VSCROLL|ES_MULTILINE|ES_READONLY|ES_AUTOVSCROLL,12,198,460,180,UD_NOTES);
    SendMessageW(update_dialog_notes,EM_SETLIMITTEXT,UPDATE_NOTES_CAP,0);
    update_dialog_check=update_dialog_control(dialog,L"BUTTON",L"Check now",WS_TABSTOP,12,386,120,28,UD_CHECK_NOW);
    update_dialog_install=update_dialog_control(dialog,L"BUTTON",L"Install update",WS_TABSTOP,292,386,180,28,UD_INSTALL);
    update_dialog_close=update_dialog_control(dialog,L"BUTTON",L"Close",WS_TABSTOP,372,422,100,28,IDCANCEL);
    EnableWindow(update_dialog_install,FALSE);
    update_dialog_sync_auto();
    /* Route status/progress posted by the workers to this dialog. */
    update_status_sink=dialog;
    update_progress_target=dialog;
    progress_last=-999;
    SetWindowPos(dialog,HWND_TOP,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE|SWP_SHOWWINDOW);
    UpdateWindow(dialog);
    return dialog;
}

/* Open the popout for the launcher's Updates… button: create, check on open,
 * and disable the owner while the dialog is alive. The main message loop
 * dispatches to the dialog through IsDialogMessageW. */
static void update_dialog_open(void){
    if(update_dialog_window){SetForegroundWindow(update_dialog_window);return;}
    if(!update_dialog_create())return;
    update_dialog_begin_check();
    if(window)EnableWindow(window,FALSE);
    SetForegroundWindow(update_dialog_window);
}
