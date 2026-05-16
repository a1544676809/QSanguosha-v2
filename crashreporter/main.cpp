// crashreporter.exe —— QSanguosha 崩溃报告 helper(纯 Win32)
// 用法: crashreporter.exe <dmp路径> <txt路径> <录像路径|""> <buildid>

// TaskDialog 系列 API 需要 Vista+;MinGW 默认 _WIN32_WINNT 过低会把它隐藏掉
#define _WIN32_WINNT 0x0600
#define WINVER 0x0600
#include <windows.h>
#include <commctrl.h>
#include <shlwapi.h>
#include <shellapi.h>
#include "third_party/miniz/miniz.h"

// 把宽字符路径转 UTF-8(miniz 接口用 char*)
static void toUtf8(const wchar_t *w, char *out, int outBytes)
{
    WideCharToMultiByte(CP_UTF8, 0, w, -1, out, outBytes, nullptr, nullptr);
}

// 取路径的文件名部分(指向原串内部)
static const wchar_t *baseName(const wchar_t *path)
{
    const wchar_t *s = wcsrchr(path, L'\\');
    return s ? s + 1 : path;
}

// 把一个文件加进 zip,zip 内名为 entryName,level 为压缩级别。失败返回 false。
static bool addFile(mz_zip_archive *zip, const wchar_t *filePath,
                    const wchar_t *entryName, mz_uint level)
{
    if (!filePath[0] || GetFileAttributesW(filePath) == INVALID_FILE_ATTRIBUTES)
        return false; // 文件不存在,跳过

    HANDLE h = CreateFileW(filePath, GENERIC_READ, FILE_SHARE_READ, nullptr,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE)
        return false;
    LARGE_INTEGER size;
    GetFileSizeEx(h, &size);
    char *data = (char *)malloc((size_t)size.QuadPart);
    DWORD read = 0;
    bool ok = data && ReadFile(h, data, (DWORD)size.QuadPart, &read, nullptr)
              && read == size.QuadPart;
    CloseHandle(h);
    if (ok) {
        char entry[260];
        toUtf8(entryName, entry, sizeof(entry));
        ok = mz_zip_writer_add_mem(zip, entry, data, read, level) != MZ_FALSE;
    }
    free(data);
    return ok;
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, LPWSTR, int)
{
    int argc = 0;
    LPWSTR *argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argc < 5) {
        MessageBoxW(nullptr, L"crashreporter 参数不足。", L"崩溃报告器", MB_OK);
        return 1;
    }
    const wchar_t *dmpPath    = argv[1];
    const wchar_t *txtPath    = argv[2];
    const wchar_t *recordPath = argv[3]; // 可能为空串
    const wchar_t *buildId    = argv[4];

    // ZIP 路径:与 dmp 同目录,crash-<...>.zip(取 dmp 文件名去扩展名)
    wchar_t zipPath[MAX_PATH];
    lstrcpyW(zipPath, dmpPath);
    wchar_t *dot = wcsrchr(zipPath, L'.');
    if (dot) lstrcpyW(dot, L".zip");

    mz_zip_archive zip;
    memset(&zip, 0, sizeof(zip));
    char zipUtf8[MAX_PATH * 2];
    toUtf8(zipPath, zipUtf8, sizeof(zipUtf8));

    bool zipOk = mz_zip_writer_init_file(&zip, zipUtf8, 0) != MZ_FALSE;
    if (zipOk) {
        addFile(&zip, dmpPath, baseName(dmpPath), MZ_BEST_COMPRESSION);
        addFile(&zip, txtPath, baseName(txtPath), MZ_BEST_COMPRESSION);
        if (recordPath[0])
            addFile(&zip, recordPath, L"record.txt", MZ_BEST_COMPRESSION);

        // 符号文件:从游戏目录 symbols/ 取对应 build 的 .debug.zip。
        // 它已是压缩态,以 store 模式(MZ_NO_COMPRESSION)直接搬入,不二次压缩。
        // symbols/ 不存在时 addFile 返回 false,自动降级为前 3 个文件。
        wchar_t selfDir[MAX_PATH];
        GetModuleFileNameW(nullptr, selfDir, MAX_PATH);
        wchar_t *slash = wcsrchr(selfDir, L'\\');
        if (slash) *(slash + 1) = 0;
        wchar_t debugZip[MAX_PATH];
        wsprintfW(debugZip, L"%ssymbols\\QSanguosha-%s.debug.zip", selfDir, buildId);
        addFile(&zip, debugZip, baseName(debugZip), MZ_NO_COMPRESSION);

        zipOk = mz_zip_writer_finalize_archive(&zip) != MZ_FALSE;
        mz_zip_writer_end(&zip);
    }

    if (!zipOk) {
        MessageBoxW(nullptr,
            L"崩溃报告打包失败。\n请手动打包游戏目录下的 dmp 文件夹,"
            L"发到百度贴吧「太阳神三国杀吧」。",
            L"QSanguosha 崩溃报告", MB_OK | MB_ICONWARNING);
        LocalFree(argv);
        return 1;
    }

    // 打包成功:删掉散落的源文件,只留 zip
    DeleteFileW(dmpPath);
    DeleteFileW(txtPath);
    if (recordPath[0]) DeleteFileW(recordPath);

    // TaskDialog 告知用户
    wchar_t content[1024];
    wsprintfW(content,
        L"已生成崩溃报告:\n%s\n\n"
        L"如果方便,请把这个文件发到\n百度贴吧「太阳神三国杀吧」,\n"
        L"帮助作者定位并修复问题。",
        baseName(zipPath));

    TASKDIALOG_BUTTON buttons[1];
    buttons[0].nButtonID = 100;
    buttons[0].pszButtonText = L"打开报告所在文件夹";

    TASKDIALOGCONFIG cfg;
    memset(&cfg, 0, sizeof(cfg));
    cfg.cbSize = sizeof(cfg);
    cfg.dwFlags = TDF_USE_COMMAND_LINKS;
    cfg.dwCommonButtons = TDCBF_CLOSE_BUTTON;
    cfg.pszWindowTitle = L"QSanguosha 崩溃报告";
    cfg.pszMainIcon = TD_WARNING_ICON;
    cfg.pszMainInstruction = L"游戏意外崩溃了,非常抱歉。";
    cfg.pszContent = content;
    cfg.pButtons = buttons;
    cfg.cButtons = 1;

    int pressed = 0;
    if (TaskDialogIndirect(&cfg, &pressed, nullptr, nullptr) == S_OK
        && pressed == 100) {
        // 打开资源管理器并高亮选中该 zip
        wchar_t param[MAX_PATH + 16];
        wsprintfW(param, L"/select,\"%s\"", zipPath);
        ShellExecuteW(nullptr, L"open", L"explorer.exe", param, nullptr, SW_SHOWNORMAL);
    }
    LocalFree(argv);
    return 0;
}
