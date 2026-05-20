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

// 放进 crash zip 的排查说明,读者是收到崩溃报告的开发者。UTF-8、带 BOM,
// 行尾 \r\n —— 让 Windows 记事本也能正确显示。
static const char *kReadme =
    "\xEF\xBB\xBF"
    "QSanguosha 崩溃报告 —— 给开发者的排查说明\r\n"
    "\r\n"
    "== 这个压缩包里有什么 ==\r\n"
    "  *.dmp        崩溃现场快照(minidump),崩溃排查的核心\r\n"
    "  *.txt        崩溃摘要,纯文本可直接读 —— 游戏版本、build id、出事阶段等\r\n"
    "  record.txt   出事对局的录像(可能没有)\r\n"
    "  config.ini   玩家本机配置(可能没有)\r\n"
    "  server.log   本次 server 启动以来的运行日志(可能没有),含房间生命周期\r\n"
    "               事件、阵亡、对局结束以及所有 qWarning/qCritical。崩溃前\r\n"
    "               最后几行通常就是直接线索。\r\n"
    "\r\n"
    "== 关于符号文件 debug.zip ==\r\n"
    "要把 dmp 里的崩溃地址翻译成源代码的函数名和行号,需要与该版本\r\n"
    "一一对应的符号文件:\r\n"
    "\r\n"
    "  QSanguosha-<build id>.debug.zip      (<build id> 见崩溃摘要 txt)\r\n"
    "\r\n"
    "为了不让每个崩溃包都膨胀十几 MB,这个崩溃报告【不含】符号文件。\r\n"
    "符号文件随游戏发行包一起发出,就放在每位玩家游戏目录的 dmp\\ 文件夹下。\r\n"
    "\r\n"
    "== 找不到对应符号文件怎么办 ==\r\n"
    "如果你本地没有这个 build id 的符号文件,向发来此崩溃报告的玩家索取:\r\n"
    "请他打开游戏安装目录下的 dmp\\ 文件夹,把里面的 QSanguosha-*.debug.zip\r\n"
    "一并发给你即可。\r\n"
    "\r\n"
    "== 请妥善保存符号文件 ==\r\n"
    "符号文件与某一次构建严格一一对应,一旦丢失,只能重新构建出同 build id\r\n"
    "的版本,或向持有它的人索取。排查这个版本的所有崩溃都依赖它,务必留存。\r\n";

// 读 .txt 摘要前若干行,看「崩溃类型:」是否含「卡死」。是 → 玩家手动上报
// 卡死,弹窗文案改成「无响应诊断」一类;否 → 按崩溃处理。读不到文件、
// 找不到该行一律按崩溃处理(保守默认)。
static bool isHangReport(const wchar_t *txtPath)
{
    HANDLE h = CreateFileW(txtPath, GENERIC_READ, FILE_SHARE_READ, nullptr,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;

    char buf[2048] = {0};
    DWORD read = 0;
    ReadFile(h, buf, sizeof(buf) - 1, &read, nullptr);
    CloseHandle(h);
    buf[read] = 0;

    // 摘要 UTF-8,「崩溃类型」/「卡死」走原始字节序,strstr 直接匹配。
    // "崩溃类型:" = E5 B4 A9 E6 BA 83 E7 B1 BB E5 9E 8B 3A
    char *line = strstr(buf, "\xE5\xB4\xA9\xE6\xBA\x83\xE7\xB1\xBB\xE5\x9E\x8B:");
    if (!line) return false;
    // 只在该行内搜「卡死」(E5 8D A1 E6 AD BB):把行尾 \n 暂时截断成 \0
    char *eol = strchr(line, '\n');
    char saved = 0;
    if (eol) { saved = *eol; *eol = 0; }
    bool hang = strstr(line, "\xE5\x8D\xA1\xE6\xAD\xBB") != nullptr;
    if (eol) *eol = saved;
    return hang;
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, LPWSTR, int)
{
    int argc = 0;
    LPWSTR *argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argc < 4) {
        MessageBoxW(nullptr, L"crashreporter 参数不足。", L"崩溃报告器", MB_OK);
        return 1;
    }
    const wchar_t *dmpPath    = argv[1];
    const wchar_t *txtPath    = argv[2];
    const wchar_t *recordPath = argv[3]; // 可能为空串
    // argv[4](若有)为 build id —— 已写进摘要 txt,崩溃报告只打包必要文件、
    // 不再单独搬运符号,故此处不用。
    const wchar_t *configPath = (argc > 5) ? argv[5] : L""; // config.ini 副本路径,可能为空 / 不存在
    const wchar_t *serverLogPath = (argc > 6) ? argv[6] : L""; // server.log 副本路径,可能为空 / 不存在

    // 先判崩溃 vs 卡死 —— 后面会 DeleteFileW(txtPath),必须在删之前读。
    bool hang = isHangReport(txtPath);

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
        if (configPath[0])
            addFile(&zip, configPath, L"config.ini", MZ_BEST_COMPRESSION);
        if (serverLogPath[0])
            addFile(&zip, serverLogPath, L"server.log", MZ_BEST_COMPRESSION);

        // 崩溃报告只打包必要文件:dmp + 摘要 txt(+ 录像 + config)。符号不进崩溃包 ——
        // 它随游戏发行包放在玩家 dmp\ 目录,这里只附一份 readme 说明取用方式。
        mz_zip_writer_add_mem(&zip, "crash-report-readme.txt",
                              kReadme, lstrlenA(kReadme), MZ_BEST_COMPRESSION);

        zipOk = mz_zip_writer_finalize_archive(&zip) != MZ_FALSE;
        mz_zip_writer_end(&zip);
    }

    if (!zipOk) {
        MessageBoxW(nullptr,
            L"崩溃报告打包失败。\n请手动打包游戏目录下的 dmp 文件夹,"
            L"发到 QQ 群 817559487。",
            L"QSanguosha 崩溃报告", MB_OK | MB_ICONWARNING);
        LocalFree(argv);
        return 1;
    }

    // 打包成功:删掉散落的源文件,只留 zip
    DeleteFileW(dmpPath);
    DeleteFileW(txtPath);
    if (recordPath[0]) DeleteFileW(recordPath);
    if (configPath[0]) DeleteFileW(configPath);
    if (serverLogPath[0]) DeleteFileW(serverLogPath);

    // TaskDialog 告知用户
    wchar_t content[1024];
    wsprintfW(content,
        hang ? L"已生成无响应诊断包:\n%s\n\n"
               L"如果方便,请把这个文件发到\nQQ 群 817559487,\n"
               L"帮助群里的大佬们排查这次卡死。"
             : L"已生成崩溃报告:\n%s\n\n"
               L"如果方便,请把这个文件发到\nQQ 群 817559487,\n"
               L"帮助群里的大佬们定位并修复问题。",
        baseName(zipPath));

    TASKDIALOG_BUTTON buttons[1];
    buttons[0].nButtonID = 100;
    buttons[0].pszButtonText = L"打开报告所在文件夹";

    TASKDIALOGCONFIG cfg;
    memset(&cfg, 0, sizeof(cfg));
    cfg.cbSize = sizeof(cfg);
    cfg.dwFlags = TDF_USE_COMMAND_LINKS;
    cfg.dwCommonButtons = TDCBF_CLOSE_BUTTON;
    cfg.pszWindowTitle = hang ? L"QSanguosha 无响应诊断" : L"QSanguosha 崩溃报告";
    cfg.pszMainIcon = hang ? TD_INFORMATION_ICON : TD_WARNING_ICON;   // 卡死不是错误,降到 info icon
    cfg.pszMainInstruction = hang ? L"游戏卡住了,诊断信息已生成。" : L"游戏意外崩溃了,非常抱歉。";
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
