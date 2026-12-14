#define wWinMain launcher_main
#include "launcher.c"
#undef wWinMain
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %d\n",__LINE__);return 1;}}while(0)
static BOOL hwnd_in_list(HWND target,const HWND *list,unsigned count){
    for(unsigned i=0;i<count;i++)if(list[i]==target)return TRUE;
    return FALSE;
}
static BOOL is_tab_control(HWND item){
    return item==launcher_tabs||item==scrobbling_tabs||item==controls_tabs;
}
static int verify_page_layout(HWND host,int page,int subtab){
    RECT client,tabs,status_sep,footer_sep;
    GetClientRect(host,&client);
    MapWindowPoints(host,HWND_DESKTOP,(POINT *)&client,2);
    GetWindowRect(launcher_tabs,&tabs);
    GetWindowRect(status_separator,&status_sep);
    GetWindowRect(footer_separator,&footer_sep);
    if(page==PAGE_CONTROLS)GetWindowRect(controls_tabs,&tabs);
    else if(page==PAGE_SCROBBLING)GetWindowRect(scrobbling_tabs,&tabs);

    LauncherGroup active=active_launcher_group(page,subtab,subtab);
    const HWND *allowed=page_controls[active];
    unsigned allowed_count=page_control_count[active];
    const HWND *shared=page_controls[GROUP_SHARED];
    unsigned shared_count=page_control_count[GROUP_SHARED];

    RECT rects[128];unsigned nrects=0;
    for(HWND child=GetWindow(host,GW_CHILD);child;child=GetWindow(child,GW_HWNDNEXT)){
        if(!IsWindowVisible(child)||is_tab_control(child))continue;
        BOOL in_page=hwnd_in_list(child,allowed,allowed_count);
        BOOL in_shared=hwnd_in_list(child,shared,shared_count);
        if(!in_page&&!in_shared){
            fprintf(stderr,"FAIL leaked control %p on page %d subtab %d\n",(void *)child,page,subtab);
            return 0;
        }
        RECT rc;GetWindowRect(child,&rc);
        if(rc.left<client.left||rc.right>client.right){
            fprintf(stderr,"FAIL horiz bounds page %d subtab %d left=%ld right=%ld (client=%ld..%ld)\n",
                page,subtab,(long)rc.left,(long)rc.right,(long)client.left,(long)client.right);
            return 0;
        }
        if(in_shared){
            if(rc.top<status_sep.top||rc.bottom>client.bottom){
                fprintf(stderr,"FAIL shared bounds page %d subtab %d top=%ld bottom=%ld (status_sep.top=%ld client.bottom=%ld)\n",
                    page,subtab,(long)rc.top,(long)rc.bottom,(long)status_sep.top,(long)client.bottom);
                return 0;
            }
        }else if(page==PAGE_SERVERS&&rc.top>=footer_sep.top){
            if(rc.bottom>client.bottom){
                fprintf(stderr,"FAIL footer bounds page %d bottom=%ld (client.bottom=%ld)\n",
                    page,(long)rc.bottom,(long)client.bottom);
                return 0;
            }
        }else if(rc.top<tabs.bottom||rc.bottom>status_sep.top){
            fprintf(stderr,"FAIL bounds page %d subtab %d top=%ld bottom=%ld (tabs.bottom=%ld status_sep.top=%ld)\n",
                page,subtab,(long)rc.top,(long)rc.bottom,(long)tabs.bottom,(long)status_sep.top);
            return 0;
        }
        for(unsigned i=0;i<nrects;i++){
            RECT hit;
            if(IntersectRect(&hit,&rects[i],&rc)){
                fprintf(stderr,"FAIL overlap page %d subtab %d (%ld,%ld,%ld,%ld) vs (%ld,%ld,%ld,%ld)\n",
                    page,subtab,(long)rects[i].left,(long)rects[i].top,(long)rects[i].right,(long)rects[i].bottom,
                    (long)rc.left,(long)rc.top,(long)rc.right,(long)rc.bottom);
                return 0;
            }
        }
        if(nrects<128)rects[nrects++]=rc;
    }
    return 1;
}
int wmain(int argc,WCHAR **argv){
    char hash[33];CHECK(lfm_md5("api_keytestmethodauth.getTokensecret",hash));CHECK(!strcmp(hash,"0bf56d6ed6962e4fd19bdf818c538e65"));
    WCHAR text[128];CHECK(lfm_text("{\"session\":{\"name\":\"snow\"},\"token\":\"abc\"}","token",text,128)&&!wcscmp(text,L"abc"));
    CHECK(lfm_text(lfm_field("{\"session\":{\"name\":\"snow\"}}","session"),"name",text,128)&&!wcscmp(text,L"snow"));
    CHECK(!lfm_text("{\"other\":\"token\"}","token",text,128));CHECK(!lfm_hex(L"invalid"));CHECK(lfm_token_valid(L"ZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZ-_"));
    if(argc==2&&wcscmp(argv[1],L"--preview")){wcsncpy(ini,argv[1],CAP-1);BOOL ok=lfm_request(FALSE);printf("Native auth token received: %s\n",ok?"yes":"no");if(!ok)wprintf(L"%ls\n",message);SecureZeroMemory(lfm_token,sizeof(lfm_token));SecureZeroMemory(lfm_url,sizeof(lfm_url));return ok?0:1;}
    WCHAR tmp[CAP],file[CAP],value[64];CHECK(GetTempPathW(CAP,tmp));CHECK(GetTempFileNameW(tmp,L"lfm",0,folder));CHECK(DeleteFileW(folder)&&CreateDirectoryW(folder,NULL));path(ini,L"server.ini");
    CHECK(WritePrivateProfileStringW(L"lastfm",L"api_key",L"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa",ini));
    CHECK(WritePrivateProfileStringW(L"lastfm",L"shared_secret",L"bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb",ini));
    CHECK(WritePrivateProfileStringW(L"lastfm",L"session_key",L"ZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZ",ini));
    CHECK(WritePrivateProfileStringW(L"lastfm",L"username",L"fixture",ini));
    WNDCLASSW cls={0};cls.lpfnWndProc=procedure;cls.hInstance=GetModuleHandleW(NULL);cls.lpszClassName=L"LastFmInlineFixture";cls.hbrBackground=(HBRUSH)(COLOR_WINDOW+1);CHECK(RegisterClassW(&cls));
    busy=TRUE;HWND host=CreateWindowW(cls.lpszClassName,L"Last.fm inline fixture",WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX,0,0,660,631,NULL,NULL,cls.hInstance,NULL);CHECK(host);CHECK(control_overflow_count==0);for(int g=0;g<GROUP_COUNT;g++){CHECK(page_control_count[g]>0&&page_control_count[g]<PAGE_GROUP_CAP);}busy=FALSE;lfm_controls();ShowWindow(host,SW_SHOW);
    SendMessageW(launcher_tabs,TCM_SETCURSEL,PAGE_SCROBBLING,0);select_launcher_page();CHECK(IsWindowVisible(lfm_link)&&IsWindowVisible(lfm_enabled)&&!IsWindowVisible(external));CHECK(GetParent(lfm_link)==host);
    GetWindowTextW(lfm_link,text,128);CHECK(!wcscmp(text,L"Link account"));
    CHECK(WritePrivateProfileStringW(L"lastfm",L"api_key",L"",ini));lfm_controls();
    CHECK(!lfm_has_api_key());GetWindowTextW(lfm_link,text,128);CHECK(!wcscmp(text,L"Get API key"));
    CHECK(WritePrivateProfileStringW(L"lastfm",L"api_key",L"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa",ini));lfm_controls();
    CHECK(lfm_has_api_key());GetWindowTextW(lfm_link,text,128);CHECK(!wcscmp(text,L"Link account"));
    wcscpy(lfm_token,L"ZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZ");wcscpy(lfm_url,L"https://www.last.fm/api/auth/");
    lfm_link_completed(8,TRUE,1000);CHECK(!lfm_poll_due(5999)&&lfm_poll_due(6000));
    busy=TRUE;CHECK(!lfm_poll_due(6000));busy=FALSE;
    lfm_last_error=14;lfm_link_completed(9,FALSE,6000);CHECK(!lfm_poll_due(10999)&&lfm_poll_due(11000));
    lfm_controls();GetWindowTextW(lfm_link,text,128);CHECK(!wcscmp(text,L"Reopen authorization"));
    lfm_last_error=0;lfm_link_completed(9,FALSE,11000);CHECK(!lfm_poll_due(40999)&&lfm_poll_due(41000));
    lfm_last_error=15;lfm_link_completed(9,FALSE,41000);CHECK(!*lfm_url&&!lfm_poll_due(50000));
    wcscpy(lfm_token,L"ZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZ");wcscpy(lfm_url,L"https://www.last.fm/api/auth/");lfm_link_completed(8,TRUE,1000);
    CHECK(!lfm_poll_due(601000)&&!*lfm_url);lfm_link_completed(9,TRUE,601000);CHECK(!lfm_poll_deadline);
    SetWindowTextW(lfm_percent,L"101");lfm_save_settings();GetPrivateProfileStringW(L"lastfm",L"scrobble_percent",L"unset",value,64,ini);CHECK(!wcscmp(value,L"unset"));
    SetWindowTextW(lfm_percent,L"80");SendMessageW(lfm_enabled,BM_SETCHECK,BST_CHECKED,0);lfm_save_settings();GetPrivateProfileStringW(L"lastfm",L"enabled",L"",value,64,ini);CHECK(!wcscmp(value,L"true"));
    SetWindowTextW(lfm_percent,L"85");
    CHECK(WritePrivateProfileStringW(L"launcher",L"skip_launcher",L"true",ini));
    CHECK(WritePrivateProfileStringW(L"launcher",L"close_on_game_start",L"true",ini));
    CHECK(launcher_preference(L"close_on_game_start"));
    CHECK(lfm_save_settings());
    GetPrivateProfileStringW(L"launcher",L"skip_launcher",L"",value,64,ini);CHECK(!wcscmp(value,L"true"));
    SetWindowTextW(lfm_secret_field,L"invalid");CHECK(!lfm_save_settings());CHECK(lfm_read_credential(L"shared_secret",value)&&!wcscmp(value,L"bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb"));lfm_reload();
    GetPrivateProfileStringW(L"lastfm",L"scrobble_percent",L"",value,64,ini);CHECK(!wcscmp(value,L"85"));
    /* Exercise the real Save button repeatedly without re-ticking Enable. */
    for(int percent=81;percent<=84;percent++){
        _snwprintf(value,64,L"%d",percent);SetWindowTextW(lfm_percent,value);
        SendMessageW(host,WM_COMMAND,MAKEWPARAM(LASTFM_SAVE,BN_CLICKED),(LPARAM)lfm_save);
        CHECK(SendMessageW(lfm_enabled,BM_GETCHECK,0,0)==BST_CHECKED);
        GetPrivateProfileStringW(L"lastfm",L"enabled",L"",value,64,ini);CHECK(!wcscmp(value,L"true"));
        CHECK(lfm_read_credential(L"session_key",value)&&!wcscmp(value,L"ZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZ"));
        CHECK(GetPrivateProfileIntW(L"lastfm",L"scrobble_percent",0,ini)==(UINT)percent);
        SendMessageW(host,WM_TIMER,1,0);SendMessageW(host,WM_ACTIVATE,WA_ACTIVE,0);
        lfm_reload();CHECK(SendMessageW(lfm_enabled,BM_GETCHECK,0,0)==BST_CHECKED);
    }
    SendMessageW(lfm_enabled,BM_SETCHECK,BST_UNCHECKED,0);CHECK(lfm_save_settings());lfm_reload();
    CHECK(SendMessageW(lfm_enabled,BM_GETCHECK,0,0)==BST_UNCHECKED);
    CHECK(lfm_read_credential(L"session_key",value)&&lfm_token_valid(value));
    SendMessageW(lfm_enabled,BM_SETCHECK,BST_CHECKED,0);SetWindowTextW(lfm_percent,L"85");CHECK(lfm_save_settings());
    WCHAR protected_value[4096];GetPrivateProfileStringW(L"lastfm",L"shared_secret",L"",protected_value,4096,ini);CHECK(!wcsncmp(protected_value,L"dpapi:",6));CHECK(!wcsstr(protected_value,L"bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb"));
    CHECK(lfm_read_credential(L"shared_secret",value)&&!wcscmp(value,L"bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb"));
    CHECK(lfm_read_credential(L"session_key",value)&&lfm_token_valid(value));
    CHECK((GetWindowLongPtrW(lfm_secret_field,GWL_STYLE)&ES_PASSWORD)!=0);
    if(argc==3&&!wcscmp(argv[1],L"--storage-test")){path(file,L"client.ini");CHECK(CopyFileW(file,argv[2],FALSE));}
    CHECK(WritePrivateProfileStringW(L"lastfm",L"session_key",L"dpapi:00",ini));CHECK(!lfm_read_credential(L"session_key",value));
    SetWindowTextW(lfm_percent,L"90");CHECK(!lfm_save_settings());
    GetPrivateProfileStringW(L"lastfm",L"session_key",L"",value,64,ini);CHECK(!wcscmp(value,L"dpapi:00"));
    GetPrivateProfileStringW(L"lastfm",L"enabled",L"",value,64,ini);CHECK(!wcscmp(value,L"true"));
    GetPrivateProfileStringW(L"lastfm",L"scrobble_percent",L"",value,64,ini);CHECK(!wcscmp(value,L"85"));
    SetWindowTextW(lfm_percent,L"85");
    CHECK(WritePrivateProfileStringW(L"lastfm",L"session_key",L"ZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZZ",ini));
    /* Tab repaint must never cover page controls or the shared footer. */
    RECT tabs,field;GetWindowRect(launcher_tabs,&tabs);GetWindowRect(lfm_key_field,&field);CHECK(tabs.bottom<=field.top);
    for(int cycle=0;cycle<3;cycle++)for(int page=0;page<PAGE_COUNT;page++){
        SendMessageW(launcher_tabs,TCM_SETCURSEL,page,0);select_launcher_page();
        RedrawWindow(host,NULL,NULL,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN|RDW_UPDATENOW);
        CHECK(IsWindowVisible(play_button)&&IsWindowVisible(status)&&IsWindowVisible(close_checkbox));
        CHECK(IsWindowVisible(graphics_resolution)==(page==PAGE_GRAPHICS));
        CHECK(IsWindowVisible(graphics_bloom)==(page==PAGE_GRAPHICS));
        CHECK(IsWindowVisible(graphics_dof)==(page==PAGE_GRAPHICS));
        CHECK(IsWindowVisible(graphics_framerate)==(page==PAGE_GRAPHICS));
        CHECK(IsWindowVisible(graphics_save)==(page==PAGE_GRAPHICS));
        CHECK(IsWindowVisible(controls_controller_bindings[0])==(page==PAGE_CONTROLS));
        CHECK(!IsWindowVisible(controls_photo_enable));
        CHECK(IsWindowVisible(language_checkbox)==(page==PAGE_LANGUAGES));
        CHECK(IsWindowVisible(logging_checkbox)==(page==PAGE_DIAGNOSTICS));
        CHECK(IsWindowVisible(external)==(page==PAGE_SERVERS));
        CHECK(IsWindowVisible(lfm_key_field)==(page==PAGE_SCROBBLING));CHECK(!IsWindowVisible(lb_token));CHECK(IsWindowVisible(scrobbling_tabs)==(page==PAGE_SCROBBLING));
        if(page==PAGE_CONTROLS){
            for(int sub=0;sub<CONTROLS_PART_COUNT;sub++){
                SendMessageW(controls_tabs,TCM_SETCURSEL,sub,0);select_launcher_page();
                CHECK(verify_page_layout(host,PAGE_CONTROLS,sub));
            }
            SendMessageW(controls_tabs,TCM_SETCURSEL,CONTROLS_CONTROLLER,0);select_launcher_page();
        }else if(page==PAGE_SCROBBLING){
            for(int sub=0;sub<3;sub++){
                SendMessageW(scrobbling_tabs,TCM_SETCURSEL,sub,0);select_launcher_page();
                CHECK(verify_page_layout(host,PAGE_SCROBBLING,sub));
            }
            SendMessageW(scrobbling_tabs,TCM_SETCURSEL,0,0);select_launcher_page();
        }else{
            CHECK(verify_page_layout(host,page,0));
        }
    }
    SendMessageW(launcher_tabs,TCM_SETCURSEL,PAGE_GRAPHICS,0);select_launcher_page();
    CHECK(GetFocus()==graphics_resolution);
    graphics_select(graphics_mode,2);graphics_select(graphics_framerate,120);graphics_select(graphics_scale,75);graphics_select(graphics_recent,50);
    SendMessageW(graphics_aa,BM_SETCHECK,BST_CHECKED,0);
    SendMessageW(graphics_bloom,BM_SETCHECK,BST_UNCHECKED,0);SendMessageW(graphics_dof,BM_SETCHECK,BST_CHECKED,0);
    SendMessageW(host,WM_COMMAND,MAKEWPARAM(GRAPHICS_SAVE,BN_CLICKED),(LPARAM)graphics_save);
    WCHAR graphics_client[CAP];path(graphics_client,L"client.ini");
    CHECK(rr_fullscreen_mode(graphics_client)==1&&graphics_bool(L"antialiasing"));
    CHECK(GetPrivateProfileIntW(L"graphics",L"ui_scale",0,graphics_client)==75);
    CHECK(GetPrivateProfileIntW(L"graphics",L"recent_tracks_limit",0,graphics_client)==50);
    CHECK(!graphics_bool(L"bloom"));CHECK(graphics_bool(L"depth_of_field"));
    CHECK(rr_framerate_limit(graphics_client)==120);
    graphics_reload();CHECK(graphics_value(graphics_recent)==50&&graphics_value(graphics_mode)==2&&graphics_value(graphics_framerate)==120);
    CHECK(SendMessageW(graphics_bloom,BM_GETCHECK,0,0)==BST_UNCHECKED);CHECK(SendMessageW(graphics_dof,BM_GETCHECK,0,0)==BST_CHECKED);
    graphics_select(graphics_framerate,RR_FPS_UNLOCKED);
    SendMessageW(host,WM_COMMAND,MAKEWPARAM(GRAPHICS_SAVE,BN_CLICKED),(LPARAM)graphics_save);
    CHECK(rr_framerate_limit(graphics_client)==RR_FPS_UNLOCKED);
    graphics_select(graphics_framerate,RR_FPS_VSYNC);
    SendMessageW(host,WM_COMMAND,MAKEWPARAM(GRAPHICS_SAVE,BN_CLICKED),(LPARAM)graphics_save);
    CHECK(rr_framerate_limit(graphics_client)==RR_FPS_VSYNC);
    CHECK(WritePrivateProfileStringW(L"graphics",L"framerate_limit",L"90",graphics_client));
    graphics_reload();CHECK(graphics_value(graphics_framerate)==90);
    SendMessageW(launcher_tabs,TCM_SETCURSEL,PAGE_CONTROLS,0);select_launcher_page();
    CHECK(IsWindowVisible(controls_controller_bindings[0])&&GetFocus()==controls_controller_bindings[0]);
    SendMessageW(controls_tabs,TCM_SETCURSEL,CONTROLS_HOTKEYS,0);select_launcher_page();
    CHECK(IsWindowVisible(controls_enable)&&GetFocus()==controls_enable);
    RECT controls_save_rect,controls_status_rect;GetWindowRect(controls_save,&controls_save_rect);GetWindowRect(status_separator,&controls_status_rect);CHECK(controls_save_rect.bottom<controls_status_rect.top);
    SendMessageW(controls_enable,BM_SETCHECK,BST_CHECKED,0);
    SetWindowTextW(controls_fov,L"-5");SetWindowTextW(controls_zoom,L"1.25");
    SendMessageW(controls_invert_x,BM_SETCHECK,BST_CHECKED,0);SendMessageW(controls_invert_y,BM_SETCHECK,BST_UNCHECKED,0);
    CHECK(controls_key_values[10]==0&&controls_key_values[11]==0&&controls_key_values[12]==VK_F9);
    controls_keyboard_assign(0,L'F');
    controls_keyboard_assign(10,L'V');
    controls_keyboard_assign(11,L'H');
    controls_pick(controls_keyboard_mouse,L"middle");
    CHECK(WritePrivateProfileStringW(L"controls",L"free_look_button",L"left_thumb",controls_ini));
    CHECK(WritePrivateProfileStringW(L"controls",L"hud_button",L"start",controls_ini));
    CHECK(WritePrivateProfileStringW(L"controls",L"photo_mode_button",L"a+b",controls_ini));
    SendMessageW(controls_photo_enable,BM_SETCHECK,BST_CHECKED,0);SendMessageW(controls_photo_hud,BM_SETCHECK,BST_UNCHECKED,0);SendMessageW(controls_photo_invert_strafe,BM_SETCHECK,BST_CHECKED,0);
    controls_keyboard_assign(12,L'P');SetWindowTextW(controls_photo_speed,L"12.5");
    SendMessageW(host,WM_COMMAND,MAKEWPARAM(CONTROLS_SAVE,BN_CLICKED),(LPARAM)controls_save);
    WCHAR client[CAP];path(client,L"client.ini");
    CHECK(GetPrivateProfileIntW(L"camera",L"race_orbit",0,client)==1&&GetPrivateProfileIntW(L"camera",L"invert_x",0,client)==1);
    CHECK(GetPrivateProfileIntW(L"camera",L"invert_y",0,client)==0);
    CHECK(GetPrivateProfileIntW(L"camera",L"photo_mode",0,client)==1&&GetPrivateProfileIntW(L"camera",L"photo_hide_hud",1,client)==0);
    CHECK(GetPrivateProfileIntW(L"camera",L"photo_invert_strafe",0,client)==1);
    GetPrivateProfileStringW(L"camera",L"free_fov_offset",L"",value,64,client);CHECK(!wcscmp(value,L"-5.00"));
    GetPrivateProfileStringW(L"camera",L"photo_speed",L"",value,64,client);CHECK(!wcscmp(value,L"12.5"));
    GetPrivateProfileStringW(L"controls",L"free_look_key",L"",value,64,client);CHECK(!wcscmp(value,L"86"));
    GetPrivateProfileStringW(L"controls",L"hud_key",L"",value,64,client);CHECK(!wcscmp(value,L"72"));
    GetPrivateProfileStringW(L"controls",L"free_look_mouse",L"",value,64,client);CHECK(!wcscmp(value,L"middle"));
    GetPrivateProfileStringW(L"keyboard",L"accelerate",L"",value,64,client);CHECK(!wcscmp(value,L"key:70"));
    GetPrivateProfileStringW(L"keyboard",L"brake",L"",value,64,client);CHECK(!wcscmp(value,L"key:40"));
    GetPrivateProfileStringW(L"controls",L"free_look_button",L"",value,64,client);CHECK(!wcscmp(value,L"left_thumb"));
    GetPrivateProfileStringW(L"controls",L"hud_button",L"",value,64,client);CHECK(!wcscmp(value,L"start"));
    GetPrivateProfileStringW(L"controls",L"photo_mode_button",L"",value,64,client);CHECK(!wcscmp(value,L"a+b"));
    GetPrivateProfileStringW(L"controls",L"photo_mode_key",L"",value,64,client);CHECK(!wcscmp(value,L"80"));
    controls_reload();
    CHECK(SendMessageW(controls_photo_enable,BM_GETCHECK,0,0)==BST_CHECKED);
    CHECK(SendMessageW(controls_photo_hud,BM_GETCHECK,0,0)==BST_UNCHECKED);
    CHECK(SendMessageW(controls_photo_invert_strafe,BM_GETCHECK,0,0)==BST_CHECKED);
    GetWindowTextW(controls_photo_speed,value,64);CHECK(!wcscmp(value,L"12.5"));
    CHECK(controls_key_values[0]==L'F'&&controls_key_values[10]==L'V'&&controls_key_values[11]==L'H'&&controls_key_values[12]==L'P');
    SendMessageW(controls_tabs,TCM_SETCURSEL,CONTROLS_KEYBOARD,0);select_launcher_page();
    SendMessageW(host,WM_COMMAND,MAKEWPARAM(CONTROLS_DEFAULTS,BN_CLICKED),(LPARAM)0);
    CHECK(controls_key_values[0]==VK_UP&&controls_key_values[10]==0&&controls_key_values[12]==VK_F9);
    CHECK(controls_key_values[5]==VK_SPACE&&controls_key_values[9]==L'R');
    for(int mode=0;mode<=2;mode++){
        CHECK(rr_save_fullscreen_mode(ini,mode));CHECK(rr_fullscreen_mode(ini)==mode);
        GetPrivateProfileStringW(L"graphics",L"borderless",L"missing",value,64,ini);CHECK(!wcscmp(value,L"missing"));
        GetPrivateProfileStringW(L"graphics",L"exclusive_fullscreen",L"missing",value,64,ini);CHECK(!wcscmp(value,L"missing"));
    }
    CHECK(rr_save_fullscreen_mode(ini,-1));CHECK(rr_fullscreen_mode(ini)==-1);
    CHECK(WritePrivateProfileStringW(L"graphics",L"borderless",L"true",ini));CHECK(rr_fullscreen_mode(ini)==1);
    CHECK(WritePrivateProfileStringW(L"graphics",L"exclusive_fullscreen",L"true",ini));CHECK(rr_fullscreen_mode(ini)==1);
    CHECK(rr_save_fullscreen_mode(ini,0));CHECK(rr_fullscreen_mode(ini)==0);
    RECT graphics_bounds,graphics_footer;GetWindowRect(graphics_save,&graphics_bounds);GetWindowRect(status_separator,&graphics_footer);CHECK(graphics_bounds.bottom<graphics_footer.top);
    CHECK(SendMessageW(launcher_tabs,TCM_GETITEMCOUNT,0,0)==PAGE_COUNT);
    CHECK(SendMessageW(scrobbling_tabs,TCM_GETITEMCOUNT,0,0)==3);
    SendMessageW(launcher_tabs,TCM_SETCURSEL,PAGE_SCROBBLING,0);select_launcher_page();
    RECT subtabs,account,save_rect,footer;
    GetWindowRect(scrobbling_tabs,&subtabs);GetWindowRect(lfm_account,&account);
    GetWindowRect(lfm_save,&save_rect);GetWindowRect(status_separator,&footer);
    CHECK(subtabs.bottom<account.top&&save_rect.bottom<footer.top);
    SetWindowTextW(lfm_percent,L"87");
    SendMessageW(scrobbling_tabs,TCM_SETCURSEL,1,0);
    NMHDR changed={scrobbling_tabs,0,TCN_SELCHANGE};SendMessageW(host,WM_NOTIFY,0,(LPARAM)&changed);
    CHECK(GetFocus()==scrobbling_tabs);
    SendMessageW(launcher_tabs,TCM_SETCURSEL,0,0);select_launcher_page();
    CHECK(!IsWindowVisible(scrobbling_tabs)&&!IsWindowVisible(lb_token));
    SendMessageW(launcher_tabs,TCM_SETCURSEL,PAGE_SCROBBLING,0);select_launcher_page();
    CHECK(SendMessageW(scrobbling_tabs,TCM_GETCURSEL,0,0)==1);
    GetWindowTextW(lfm_percent,value,64);CHECK(!wcscmp(value,L"87"));
    SetWindowTextW(lfm_percent,L"85");
    CHECK(IsWindowVisible(lb_save)&&IsWindowVisible(lb_token)&&!IsWindowVisible(lfm_save));
    CHECK((GetWindowLongPtrW(lb_token,GWL_STYLE)&ES_PASSWORD)!=0);
    CHECK(lb_token_valid(L"12345678-1234-1234-1234-123456789abc")&&!lb_token_valid(L"00000000-0000-0000-0000-000000000000"));
    SetWindowTextW(lb_token,L"12345678-1234-1234-1234-123456789abc");SendMessageW(lb_enabled,BM_SETCHECK,BST_CHECKED,0);
    SetWindowTextW(lb_percent,L"80");CHECK(lb_save_settings());
    CHECK(scrobble_read_credential(L"listenbrainz",L"user_token",value)&&!wcscmp(value,L"12345678-1234-1234-1234-123456789abc"));
    GetPrivateProfileStringW(L"listenbrainz",L"user_token",L"",protected_value,4096,ini);CHECK(!wcsncmp(protected_value,L"dpapi:",6));
    CHECK(lfm_read_credential(L"api_key",value)&&!wcscmp(value,L"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"));
    SetWindowTextW(lb_percent,L"85");CHECK(lb_save_settings());lb_reload();CHECK(SendMessageW(lb_enabled,BM_GETCHECK,0,0)==BST_CHECKED);
    SetWindowTextW(lb_percent,L"101");CHECK(!lb_save_settings());CHECK(GetPrivateProfileIntW(L"listenbrainz",L"scrobble_percent",0,ini)==85);lb_reload();
    RECT lbrect,separator;GetWindowRect(lb_save,&lbrect);GetWindowRect(status_separator,&separator);CHECK(lbrect.bottom<separator.top);
    if(argc==3&&!wcscmp(argv[1],L"--storage-test")){path(file,L"client.ini");CHECK(CopyFileW(file,argv[2],FALSE));}
    CHECK(WritePrivateProfileStringW(L"listenbrainz",L"user_token",L"dpapi:00",ini));CHECK(!lb_save_settings());
    GetPrivateProfileStringW(L"listenbrainz",L"user_token",L"",value,64,ini);CHECK(!wcscmp(value,L"dpapi:00"));
    SendMessageW(scrobbling_tabs,TCM_SETCURSEL,2,0);SendMessageW(host,WM_NOTIFY,0,(LPARAM)&changed);
    CHECK(IsWindowVisible(libre_save)&&!IsWindowVisible(lb_token)&&!IsWindowVisible(lfm_save));
    GetWindowRect(libre_save,&save_rect);CHECK(save_rect.bottom<footer.top);
    CHECK(scrobble_store_credentials(L"librefm",LIBRE_KEY,LIBRE_SECRET,L"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa",L"fixture",FALSE,NULL));libre_reload();
    SendMessageW(libre_enabled,BM_SETCHECK,BST_CHECKED,0);SetWindowTextW(libre_percent,L"95");CHECK(libre_save_settings());
    CHECK(GetPrivateProfileIntW(L"librefm",L"scrobble_percent",0,ini)==95);
    CHECK(scrobble_read_credential(L"librefm",L"session_key",value)&&!wcscmp(value,L"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"));
    GetPrivateProfileStringW(L"librefm",L"session_key",L"",protected_value,4096,ini);CHECK(!wcsncmp(protected_value,L"dpapi:",6));
    CHECK(lfm_read_credential(L"api_key",value)&&!wcscmp(value,L"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"));
    SetWindowTextW(libre_percent,L"0");CHECK(!libre_save_settings());libre_reload();
    CHECK((GetWindowLongPtrW(libre_key_field,GWL_STYLE)&ES_PASSWORD)!=0);
    SetWindowTextW(libre_key_field,L"invalid");CHECK(!libre_save_settings());libre_reload();
    SetWindowTextW(libre_key_field,L"cccccccccccccccccccccccccccccccc");CHECK(libre_save_settings());
    CHECK(libre_read_key(value)&&!wcscmp(value,L"cccccccccccccccccccccccccccccccc"));
    CHECK(scrobble_read_credential(L"librefm",L"session_key",value)&&!*value);
    CHECK(SendMessageW(libre_enabled,BM_GETCHECK,0,0)==BST_UNCHECKED);
    GetPrivateProfileStringW(L"librefm",L"api_key",L"",protected_value,4096,ini);CHECK(!wcsncmp(protected_value,L"dpapi:",6));
    CHECK(WritePrivateProfileStringW(L"librefm",L"session_key",L"dpapi:00",ini));CHECK(!libre_save_settings());
    wcscpy(libre_token,L"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa");wcscpy(libre_url,L"https://libre.fm/api/auth/");
    libre_link_completed(8,TRUE,1000);CHECK(!libre_poll_due(5999)&&libre_poll_due(6000));
    libre_last_error=14;libre_link_completed(9,FALSE,6000);CHECK(!libre_poll_due(10999)&&libre_poll_due(11000));
    libre_unlink();CHECK(!libre_poll_deadline);CHECK(libre_read_key(value)&&!wcscmp(value,L"cccccccccccccccccccccccccccccccc"));
    CHECK(scrobble_read_credential(L"librefm",L"session_key",value)&&!*value);
    if(argc==2){DWORD until=GetTickCount()+4000;MSG msg;while((LONG)(until-GetTickCount())>0){while(PeekMessageW(&msg,NULL,0,0,PM_REMOVE)){TranslateMessage(&msg);DispatchMessageW(&msg);}Sleep(10);}}
    SetWindowTextW(lfm_key_field,L"cccccccccccccccccccccccccccccccc");CHECK(lfm_save_settings());
    CHECK(lfm_read_credential(L"session_key",value)&&!*value);GetPrivateProfileStringW(L"lastfm",L"enabled",L"",value,64,ini);CHECK(!wcscmp(value,L"false"));
    lfm_unlink();GetPrivateProfileStringW(L"lastfm",L"session_key",L"",value,64,ini);CHECK(!*value);CHECK(lfm_read_credential(L"api_key",value)&&lfm_hex(value));
    SendMessageW(launcher_tabs,TCM_SETCURSEL,0,0);select_launcher_page();CHECK(!IsWindowVisible(lfm_enabled)&&!IsWindowVisible(lfm_key_field)&&!IsWindowVisible(lfm_secret_field)&&!IsWindowVisible(lfm_save)&&IsWindowVisible(external));
    SendMessageW(close_checkbox,BM_SETCHECK,BST_CHECKED,0);
    SendMessageW(host,WM_COMMAND,MAKEWPARAM(CLOSE_LAUNCHER,BN_CLICKED),(LPARAM)close_checkbox);
    GetPrivateProfileStringW(L"launcher",L"close_on_game_start",L"",value,64,ini);CHECK(!wcscmp(value,L"true"));
    SendMessageW(close_checkbox,BM_SETCHECK,BST_UNCHECKED,0);
    SendMessageW(host,WM_COMMAND,MAKEWPARAM(CLOSE_LAUNCHER,BN_CLICKED),(LPARAM)close_checkbox);
    GetPrivateProfileStringW(L"launcher",L"close_on_game_start",L"",value,64,ini);CHECK(!wcscmp(value,L"false"));
    SendMessageW(close_checkbox,BM_SETCHECK,BST_CHECKED,0);CHECK(save());
    GetPrivateProfileStringW(L"launcher",L"close_on_game_start",L"",value,64,ini);CHECK(!wcscmp(value,L"true"));
    DestroyWindow(host);
    path(file,L"client.ini");DeleteFileW(file);DeleteFileW(ini);RemoveDirectoryW(folder);
    puts("PASS: Last.fm, ListenBrainz and Libre.fm subtabs, DPAPI sessions, thresholds, persistence, layout and disconnect");return 0;
}
