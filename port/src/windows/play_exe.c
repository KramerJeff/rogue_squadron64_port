#include <windows.h>
#include <commdlg.h>
#include <objbase.h>
#include <shlobj.h>

#include <stdio.h>
#include <stdlib.h>

#include "../app_start.h"
#include "../os/os_internal.h"
#include "play.h"

#define TITLE "Rogue Squadron 64"
#define PATH_SIZE 1024
#define CLOSING_MS 3000
#define LOOK_MS 50

static char root[PATH_SIZE];
static int told;

static int to_narrow(const wchar_t *from, char *to, size_t size) {
    return WideCharToMultiByte(CP_ACP, 0, from, -1, to, (int)size, NULL, NULL) > 0;
}

static void tell(const char *message) {
    told = 1;
    MessageBoxA(NULL, message, TITLE, MB_OK | MB_ICONERROR);
}

static int pick(char *path, size_t size) {
    wchar_t name[PATH_SIZE] = L"";
    OPENFILENAMEW ask;
    memset(&ask, 0, sizeof(ask));
    ask.lStructSize = sizeof(ask);
    ask.lpstrFilter = L"N64 ROM (*.z64)\0*.z64\0All files\0*.*\0";
    ask.lpstrFile = name;
    ask.nMaxFile = PATH_SIZE;
    ask.lpstrTitle = L"Pick your Star Wars: Rogue Squadron (USA 1.0) ROM";
    ask.Flags = OFN_FILEMUSTEXIST | OFN_HIDEREADONLY | OFN_NOCHANGEDIR;
    return GetOpenFileNameW(&ask) && to_narrow(name, path, size);
}

static int again(const char *message) {
    return MessageBoxA(NULL, message, TITLE, MB_RETRYCANCEL | MB_ICONWARNING) == IDRETRY;
}

static void rom_rejected(const char *message) {
    char text[512];
    rs64_play_forget_rom(root);
    snprintf(text, sizeof(text), "%s.\n\nThe game's copy of the ROM was deleted. Open the game again to pick it.", message);
    tell(text);
}

static void attach(FILE *stream, const char *mode) {
    if (fileno(stream) < 0) {
        freopen("NUL", mode, stream);
        setvbuf(stream, NULL, _IONBF, 0);
    }
}

static int find_root(void) {
    const char *chosen = getenv("RS64_DATA_DIR");
    wchar_t folder[MAX_PATH];
    char narrow[PATH_SIZE];
    if (chosen != NULL && chosen[0] != '\0') {
        return snprintf(root, sizeof(root), "%s", chosen) < (int)sizeof(root);
    }
    return SHGetFolderPathW(NULL, CSIDL_APPDATA | CSIDL_FLAG_CREATE, NULL, SHGFP_TYPE_CURRENT, folder) == S_OK &&
           to_narrow(folder, narrow, sizeof(narrow)) &&
           snprintf(root, sizeof(root), "%s/" TITLE, narrow) < (int)sizeof(root);
}

static int only_copy(void) {
    char name[MAX_PATH];
    char *c;
    HANDLE mine;
    int waited;
    if (snprintf(name, sizeof(name), "%s", root) >= (int)sizeof(name)) {
        return 1;
    }
    for (c = name; *c != '\0'; c++) {
        if (*c == '\\') {
            *c = '/';
        }
    }
    for (waited = 0; waited <= CLOSING_MS; waited += LOOK_MS) {
        mine = CreateMutexA(NULL, FALSE, name);
        if (mine == NULL || GetLastError() != ERROR_ALREADY_EXISTS) {
            return 1;
        }
        CloseHandle(mine);
        Sleep(LOOK_MS);
    }
    return 0;
}

static int start_again(void) {
    wchar_t exe[PATH_SIZE];
    STARTUPINFOW start;
    PROCESS_INFORMATION made;
    DWORD n = GetModuleFileNameW(NULL, exe, PATH_SIZE);
    memset(&start, 0, sizeof(start));
    start.cb = sizeof(start);
    if (n == 0 || n == PATH_SIZE || !CreateProcessW(exe, GetCommandLineW(), NULL, NULL, FALSE, 0, NULL, NULL, &start, &made)) {
        return 0;
    }
    CloseHandle(made.hThread);
    CloseHandle(made.hProcess);
    return 1;
}

int main(int argc, char **argv) {
    static const Rs64AppHooks hooks = {NULL, tell, rom_rejected};
    static const Rs64PlayUi ui = {pick, again, rs64_rom_load};
    char **args;
    int ready;
    int result;
    attach(stdin, "rb");
    attach(stdout, "wb");
    attach(stderr, "wb");
    if (!find_root() || rs64_play_folders(root) != 0) {
        tell("The game couldn't make its folder for saves.");
        return 2;
    }
    if (!only_copy()) {
        tell("The game is already running.");
        return 1;
    }
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    ready = rs64_play_rom(root, &ui);
    CoUninitialize();
    if (ready == RS64_PLAY_CLOSED) {
        return 0;
    }
    if (ready == RS64_PLAY_FAILED) {
        tell("The game couldn't save its copy of the ROM.");
        return 2;
    }
    if (ready == RS64_PLAY_RESTART) {
        if (!start_again()) {
            tell("The ROM was copied. Open the game again to play.");
        }
        return 0;
    }
    args = rs64_play_args(root, argc, argv);
    if (args == NULL) {
        tell("The path to the game's folder is too long.");
        return 2;
    }
    rs64_app_hooks_set(&hooks);
    result = rs64_main(argc + RS64_PLAY_OWN_ARGS, args);
    if (result != 0 && !told) {
        tell("The game couldn't start. logs\\last_run.log in the game's data folder may say why.");
    }
    return result;
}
