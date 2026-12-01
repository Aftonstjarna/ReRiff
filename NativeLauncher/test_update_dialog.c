/* Exercise the Customs-style popout update dialog: creation and layout, the
 * channel selector and auto-update preference sync with the launcher, the
 * Check now / Install button state transitions, the release-notes box and the
 * Close cancellation. Runs with update_dialog_no_worker so no real network
 * worker is ever spawned. */
#define wWinMain LauncherMainForTest
#include "launcher.c"
#undef wWinMain
#define CHECK(c) do { if(!(c)){ printf("FAIL %d: %s\n", __LINE__, #c); return 1; } } while(0)

int main(void) {
    WCHAR tmp[CAP], root[CAP], marker[CAP], text[512];
    CHECK(GetTempPathW(CAP,tmp));
    CHECK(GetTempFileNameW(tmp,L"rud",0,root));
    CHECK(DeleteFileW(root)&&CreateDirectoryW(root,NULL));
    wcscpy(folder,root);
    path(ini,L"server.ini");
    path(marker,L"localserver\\client-channel.ini");
    WCHAR localdir[CAP];path(localdir,L"localserver");
    CHECK(CreateDirectoryW(localdir,NULL));
    WritePrivateProfileStringW(L"client",L"channel",L"stable",marker);
    load_channel();

    /* The owner window supplies the shared launcher controls and HWND. */
    WNDCLASSW cls={0};cls.lpfnWndProc=procedure;cls.hInstance=GetModuleHandleW(NULL);cls.lpszClassName=L"UpdateDialogTest";
    RegisterClassW(&cls);busy=TRUE;
    HWND host=CreateWindowW(cls.lpszClassName,L"",WS_OVERLAPPED,0,0,660,631,NULL,NULL,cls.hInstance,NULL);
    CHECK(host);
    update_dialog_no_worker=TRUE;

    HWND dialog=update_dialog_create();
    CHECK(dialog&&update_dialog_window==dialog);

    /* 484x454 client area, caption and system menu, centered on the owner. */
    DWORD style=(DWORD)GetWindowLongW(dialog,GWL_STYLE);
    CHECK((style&WS_CAPTION)&&(style&WS_SYSMENU));
    RECT client;CHECK(GetClientRect(dialog,&client));
    CHECK(client.right-client.left==484&&client.bottom-client.top==454);
    CHECK(update_status_sink==dialog&&update_progress_target==dialog);

    HWND installed=GetDlgItem(dialog,UD_INSTALLED);
    HWND channel=GetDlgItem(dialog,UD_CHANNEL);
    HWND auto_chk=GetDlgItem(dialog,UD_AUTO_UPDATE);
    HWND status=GetDlgItem(dialog,UD_STATUS);
    HWND progress=GetDlgItem(dialog,UD_PROGRESS);
    HWND notes=GetDlgItem(dialog,UD_NOTES);
    HWND check_now=GetDlgItem(dialog,UD_CHECK_NOW);
    HWND install=GetDlgItem(dialog,UD_INSTALL);
    HWND close=GetDlgItem(dialog,IDCANCEL);
    CHECK(installed&&channel&&auto_chk&&status&&progress&&notes&&check_now&&install&&close);

    GetWindowTextW(installed,text,512);
    CHECK(wcsstr(text,L"Installed version:")&&wcsstr(text,RERIFF_WIDE_LITERAL(RERIFF_VERSION)));
    CHECK(SendMessageW(channel,CB_GETCOUNT,0,0)==2&&SendMessageW(channel,CB_GETCURSEL,0,0)==0);
    LONG notes_style=GetWindowLongW(notes,GWL_STYLE);
    CHECK((notes_style&ES_READONLY)&&(notes_style&ES_MULTILINE)&&(notes_style&WS_VSCROLL)&&(notes_style&ES_AUTOVSCROLL));
    CHECK(!IsWindowEnabled(install));

    /* Channel selector drives requested_experimental and the launcher checkbox. */
    SendMessageW(channel,CB_SETCURSEL,1,0);
    SendMessageW(dialog,WM_COMMAND,MAKEWPARAM(UD_CHANNEL,CBN_SELCHANGE),(LPARAM)channel);
    CHECK(requested_experimental&&SendMessageW(experimental_checkbox,BM_GETCHECK,0,0)==BST_CHECKED);
    SendMessageW(channel,CB_SETCURSEL,0,0);
    SendMessageW(dialog,WM_COMMAND,MAKEWPARAM(UD_CHANNEL,CBN_SELCHANGE),(LPARAM)channel);
    CHECK(!requested_experimental&&SendMessageW(experimental_checkbox,BM_GETCHECK,0,0)==BST_UNCHECKED);

    /* Auto-update-when-skipped writes [launcher] auto_update_on_skip and stays
     * synced with the main launcher's checkbox. */
    SendMessageW(auto_chk,BM_SETCHECK,BST_CHECKED,0);
    SendMessageW(dialog,WM_COMMAND,MAKEWPARAM(UD_AUTO_UPDATE,BN_CLICKED),(LPARAM)auto_chk);
    CHECK(launcher_preference(L"auto_update_on_skip")&&SendMessageW(auto_update_checkbox,BM_GETCHECK,0,0)==BST_CHECKED);
    SendMessageW(auto_chk,BM_SETCHECK,BST_UNCHECKED,0);
    SendMessageW(dialog,WM_COMMAND,MAKEWPARAM(UD_AUTO_UPDATE,BN_CLICKED),(LPARAM)auto_chk);
    CHECK(!launcher_preference(L"auto_update_on_skip")&&SendMessageW(auto_update_checkbox,BM_GETCHECK,0,0)==BST_UNCHECKED);

    /* Check now enters the checking state (no worker is spawned in this test). */
    SendMessageW(dialog,WM_COMMAND,MAKEWPARAM(UD_CHECK_NOW,BN_CLICKED),(LPARAM)check_now);
    GetWindowTextW(status,text,512);
    CHECK(!wcscmp(text,L"Checking published GitHub releases..."));
    CHECK(!IsWindowEnabled(check_now)&&!IsWindowEnabled(install)&&!IsWindowEnabled(channel));

    /* An available candidate enables and relabels Install. */
    UpdateCandidate cand;memset(&cand,0,sizeof(cand));
    cand.available=TRUE;wcscpy(cand.version,L"1.6.0");
    wcscpy(cand.status_text,L"Version 1.6.0 is available.");
    wcscpy(cand.notes,L"Example release notes.");
    update_dialog_apply_candidate(dialog,&cand,TRUE);
    GetWindowTextW(status,text,512);
    CHECK(!wcscmp(text,L"Version 1.6.0 is available."));
    CHECK(IsWindowEnabled(install)&&IsWindowEnabled(check_now));
    GetWindowTextW(install,text,512);CHECK(!wcscmp(text,L"Install 1.6.0"));
    GetWindowTextW(notes,text,512);CHECK(wcsstr(text,L"Example release notes."));

    /* An up-to-date candidate disables Install and restores the plain label. */
    UpdateCandidate up;memset(&up,0,sizeof(up));
    wcscpy(up.status_text,L"You have the latest published release on this channel.");
    update_dialog_apply_candidate(dialog,&up,TRUE);
    GetWindowTextW(status,text,512);
    CHECK(!wcscmp(text,L"ReRiff is up to date."));
    CHECK(!IsWindowEnabled(install));
    GetWindowTextW(install,text,512);CHECK(!wcscmp(text,L"Install update"));

    /* A failed check shows the retained failure details in the notes box. */
    wcscpy(update_failure,L"Could not read the GitHub release list.");
    update_work[0]=0;
    UpdateCandidate err;memset(&err,0,sizeof(err));
    wcscpy(err.status_text,L"Update failed; installed files were retained.");
    update_dialog_apply_candidate(dialog,&err,FALSE);
    GetWindowTextW(status,text,512);
    CHECK(wcsstr(text,L"Update failed"));
    GetWindowTextW(notes,text,512);
    CHECK(wcsstr(text,L"Could not read the GitHub release list"));
    CHECK(!IsWindowEnabled(install));

    /* Close cancels an in-progress operation instead of closing, then a second
     * Close (now idle) destroys the dialog. */
    InterlockedExchange(&update_dialog_busy,1);
    SendMessageW(dialog,WM_COMMAND,IDCANCEL,0);
    CHECK(update_cancelled()&&update_dialog_window==dialog&&!IsWindowEnabled(close));
    update_clear_cancel();InterlockedExchange(&update_dialog_busy,0);EnableWindow(close,TRUE);
    SendMessageW(dialog,WM_COMMAND,IDCANCEL,0);
    CHECK(update_dialog_window==NULL&&update_status_sink==NULL&&update_progress_target==NULL);

    DestroyWindow(host);
    { WCHAR client[CAP];path(client,L"client.ini");DeleteFileW(client);path(client,L"singleplayer.ini");DeleteFileW(client);}
    DeleteFileW(ini);DeleteFileW(marker);RemoveDirectoryW(localdir);RemoveDirectoryW(root);
    puts("PASS: popout update dialog creation, channel and auto-update sync, button state transitions, release notes and Close cancellation");return 0;
}
