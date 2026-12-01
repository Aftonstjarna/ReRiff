#define wWinMain LauncherMainForTest
#include "launcher.c"
#undef wWinMain
#define CHECK(value) do { if(!(value)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#value);return 1;} } while(0)

int main(void) {
    GetModuleFileNameW(NULL,folder,CAP);WCHAR *slash=wcsrchr(folder,L'\\');CHECK(slash);*slash=0;
    WCHAR game[CAP],command[CAP];path(game,L"Game.exe");
    BOOL skip,selftest;
    LPWSTR forwarded[]={L"ReRiff-Launcher.exe",game,L"--windowed",L"space value",L"quote\"value",L"C:\\trailing\\",L"",L"音楽"};
    CHECK(parse_launcher_arguments(8,forwarded,&skip,&selftest));
    CHECK(!skip&&!selftest&&game_command(command));
    int count;LPWSTR *decoded=CommandLineToArgvW(command,&count);
    CHECK(decoded&&count==7);
    for(int i=0;i<count;i++)CHECK(!wcscmp(decoded[i],forwarded[i+1]));
    LocalFree(decoded);
    LPWSTR direct[]={L"ReRiff-Launcher.exe",L"--skip"};
    CHECK(parse_launcher_arguments(2,direct,&skip,&selftest)&&skip&&!*game_arguments);
    path(ini,L"skip-preference-test.ini");DeleteFileW(ini);
    CHECK(!should_skip_launcher(FALSE));
    CHECK(WritePrivateProfileStringW(L"launcher",L"skip_launcher",L"true",ini));
    CHECK(should_skip_launcher(FALSE));
    LPWSTR show[]={L"ReRiff-Launcher.exe",L"--show-launcher"};
    CHECK(parse_launcher_arguments(2,show,&skip,&selftest)&&!should_skip_launcher(skip));
    LPWSTR alias[]={L"ReRiff-Launcher.exe",L"--launcher-skip"};
    CHECK(parse_launcher_arguments(2,alias,&skip,&selftest)&&should_skip_launcher(skip));
    CHECK(WritePrivateProfileStringW(L"launcher",L"skip_launcher",L"false",ini));
    CHECK(!should_skip_launcher(FALSE));DeleteFileW(ini);
    LPWSTR bridge[]={L"ReRiff-Launcher.exe",L"--skip-launcher",L"--",game,L"--game-option"};
    CHECK(parse_launcher_arguments(5,bridge,&skip,&selftest)&&skip&&!selftest);
    LPWSTR appended_test[]={L"ReRiff-Launcher.exe",game,L"--test-auto-update",L"space value"};
    CHECK(parse_launcher_arguments(4,appended_test,&skip,&selftest)&&skip&&force_auto_reinstall);
    CHECK(!wcsstr(game_arguments,L"--test-auto-update")&&wcsstr(game_arguments,L"space value"));
    LPWSTR standalone_test[]={L"ReRiff-Launcher.exe",L"--test-auto-update"};
    CHECK(parse_launcher_arguments(2,standalone_test,&skip,&selftest)&&skip&&force_auto_reinstall);
    LPWSTR unknown[]={L"ReRiff-Launcher.exe",L"C:\\another-installation\\Game.exe"};
    CHECK(!parse_launcher_arguments(2,unknown,&skip,&selftest));
    LPWSTR placeholder[]={L"ReRiff-Launcher.exe",L"%command%"};
    CHECK(!parse_launcher_arguments(2,placeholder,&skip,&selftest));
    LPWSTR missing[]={L"ReRiff-Launcher.exe",L"--"};
    CHECK(!parse_launcher_arguments(2,missing,&skip,&selftest));
    LPWSTR restart[]={L"ReRiff-Launcher.exe",L"--restart-game",L"12345",L"--skip-launcher",L"--",game,L"space value"};
    CHECK(parse_launcher_arguments(7,restart,&skip,&selftest)&&restart_parent_pid==12345&&skip);
    LPWSTR bad_restart[]={L"ReRiff-Launcher.exe",L"--restart-game",L"0"};
    CHECK(!parse_launcher_arguments(3,bad_restart,&skip,&selftest));
    bad_restart[2]=L"123bad";
    CHECK(!parse_launcher_arguments(3,bad_restart,&skip,&selftest));
    static WCHAR oversized[CAP];for(int i=0;i<CAP-1;i++)oversized[i]=L'x';
    LPWSTR too_long[]={L"ReRiff-Launcher.exe",game,oversized};
    CHECK(!parse_launcher_arguments(3,too_long,&skip,&selftest));
    /* Direct shared-quoting round-trip through the Windows parser. The first
     * token is the program name; the tricky values are later arguments because
     * CommandLineToArgvW special-cases argv[0] under Wine. */
    {
        WCHAR built[CAP];
        const WCHAR *pieces[]={L"program.exe",L"C:\\Games\\",L"space value",L"quote\"value",L"back\\\"slash",L"",L"音楽",L"--windowed"};
        CHECK(rr_cmd_build(built,CAP,pieces,8));
        int n;LPWSTR *round=CommandLineToArgvW(built,&n);
        CHECK(round&&n==8);
        for(int i=0;i<n;i++)CHECK(!wcscmp(round[i],pieces[i]));
        LocalFree(round);
        /* A buffer too small for the closing quote must refuse, never drop it. */
        WCHAR tiny[12];size_t u=0;
        CHECK(!rr_cmd_append_arg(tiny,12,&u,L"C:\\Games\\"));
        /* Exact fit (12 characters plus terminator) yields the doubled quoting. */
        WCHAR fit[13];size_t v=0;
        CHECK(rr_cmd_append_arg(fit,13,&v,L"C:\\Games\\")&&v==12);
        CHECK(!wcscmp(fit,L"\"C:\\Games\\\\\""));
    }
    puts("PASS: Steam command forwarding, argument quoting/Unicode, skip aliases, and invalid-command refusal");
    return 0;
}
