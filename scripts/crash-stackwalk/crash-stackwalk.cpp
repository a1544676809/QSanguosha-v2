// crash-stackwalk —— 离线对 QSanguosha 的 minidump 走栈
//
// 读崩溃 .dmp,对其中每个线程走出调用栈,逐帧输出「模块名 + 模块内偏移 +
// 符号化用虚拟地址」。不做符号化 —— 符号化(addr2line 读 DWARF)由
// unpack-crash.ps1 负责。
//
// x64 走栈要靠各模块的 .pdata/.xdata 展开信息。MiniDumpNormal 类型的 dump
// 只含「写 dump 那一刻在栈上的模块」的展开信息(ntdll 等),不含游戏自己
// QSanguosha.exe 的。所以本工具不指望 dbghelp 自动找展开信息,而是自己按
// 搜索目录定位各模块文件、内存映射、把 .pdata/.xdata 喂给 StackWalk64:
//   - 自定义「函数表查询」回调:从模块文件的 .pdata 二分查 RUNTIME_FUNCTION;
//   - 「读内存」回调在 dump 内存流里找不到时,回退到映射的模块文件读取
//     (.xdata 展开码、.text 等不可变节都这样拿)。
//
// 用法:  crash-stackwalk <crash.dmp> <搜索目录1> [搜索目录2 ...]
//   搜索目录   逐个目录按文件名找该次构建的 QSanguosha.exe 与各 DLL,
//              找不到再退到 System32。第一个命中的目录优先(故匹配版本的
//              exe 应放前面)。
//
// 编译:  g++ -O2 -std=c++11 -static -o crash-stackwalk.exe crash-stackwalk.cpp -ldbghelp
//
// 输出格式(每行一条,便于 PowerShell 解析):
//   MODULE  <name> base=0x<hex> loaded=<0|1>
//   THREAD  <tid> <crashing|normal>
//   FRAME   <module> +0x<offset> va=0x<va>
//   ERROR   <message>

#include <windows.h>
#include <dbghelp.h>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace {

BYTE* g_dump = nullptr;                  // 映射进内存的 .dmp 基址
MINIDUMP_MODULE_LIST*   g_modules = nullptr;
MINIDUMP_THREAD_LIST*   g_threads = nullptr;
MINIDUMP_MEMORY_LIST*   g_mem     = nullptr;   // 32 位内存流(MiniDumpNormal 常见)
MINIDUMP_MEMORY64_LIST* g_mem64   = nullptr;   // 64 位内存流(全内存 dump)
DWORD g_crashTid = 0;                    // 异常流记录的崩溃线程 id

const HANDLE kProc = (HANDLE)0x1;        // 传给 StackWalk64 的伪进程句柄,回调里不用

// 取某个 dump 流的指针;找不到返回 nullptr。
void* stream(MINIDUMP_STREAM_TYPE type)
{
    MINIDUMP_DIRECTORY* dir = nullptr;
    void* data = nullptr;
    ULONG size = 0;
    if (!MiniDumpReadDumpStream(g_dump, type, &dir, &data, &size))
        return nullptr;
    return data;
}

// MINIDUMP_STRING(ULONG Length 字节数 + WCHAR[])转 UTF-8。
std::string dumpString(RVA rva)
{
    if (!rva) return std::string();
    MINIDUMP_STRING* s = (MINIDUMP_STRING*)(g_dump + rva);
    int wlen = (int)(s->Length / sizeof(WCHAR));
    if (wlen <= 0) return std::string();
    int n = WideCharToMultiByte(CP_UTF8, 0, s->Buffer, wlen,
                                nullptr, 0, nullptr, nullptr);
    std::string out(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, s->Buffer, wlen, &out[0], n,
                        nullptr, nullptr);
    return out;
}

// 取路径里的纯文件名段(去掉 player 机器上的目录前缀)。
std::string baseName(const std::string& path)
{
    size_t p = path.find_last_of("\\/");
    return p == std::string::npos ? path : path.substr(p + 1);
}

// 每个模块解析后的信息。
struct ModInfo {
    std::string name;       // 文件名
    ULONG64 base;           // dump 里的加载基址
    ULONG   size;
    ULONG64 imageBase;      // 磁盘 PE 的首选 ImageBase(0 = 没映射上文件)

    // 内存映射的模块文件 —— 走栈要从这里读 .pdata/.xdata。
    BYTE*   file;           // 文件映射基址(nullptr = 没找到文件)
    DWORD   fileSize;
    IMAGE_SECTION_HEADER* sections;   // 指进 file 的节表
    int     numSections;
    DWORD   sizeOfHeaders;
    DWORD   pdataRva;       // 异常目录(.pdata)的 RVA 与字节数
    DWORD   pdataSize;
};
std::vector<ModInfo> g_mods;

// 找运行时地址属于哪个模块。
ModInfo* modAt(ULONG64 addr)
{
    for (size_t i = 0; i < g_mods.size(); ++i)
        if (addr >= g_mods[i].base && addr < g_mods[i].base + g_mods[i].size)
            return &g_mods[i];
    return nullptr;
}

// 把模块内 RVA 映射到磁盘文件里的指针;avail 返回该处往后连续可读字节数。
// 失败(无文件 / RVA 落在节的未初始化区 / 越界)返回 nullptr。
BYTE* fileAtRva(ModInfo* m, DWORD rva, DWORD* avail)
{
    if (!m->file) return nullptr;
    // PE 头区:文件偏移与 RVA 一致。
    if (rva < m->sizeOfHeaders) {
        if (rva >= m->fileSize) return nullptr;
        if (avail) *avail = m->fileSize - rva;
        return m->file + rva;
    }
    for (int i = 0; i < m->numSections; ++i) {
        IMAGE_SECTION_HEADER& s = m->sections[i];
        DWORD vsize = s.Misc.VirtualSize ? s.Misc.VirtualSize : s.SizeOfRawData;
        if (rva < s.VirtualAddress || rva >= s.VirtualAddress + vsize)
            continue;
        DWORD off = rva - s.VirtualAddress;
        if (off >= s.SizeOfRawData) return nullptr;   // 节的未初始化尾部
        DWORD foff = s.PointerToRawData + off;
        if (foff >= m->fileSize) return nullptr;
        DWORD a1 = s.SizeOfRawData - off;
        DWORD a2 = m->fileSize - foff;
        if (avail) *avail = a1 < a2 ? a1 : a2;
        return m->file + foff;
    }
    return nullptr;
}

// StackWalk64 的读内存回调:先查 dump 内存流;查不到再回退到模块文件
// —— .xdata 展开码、.text 等不可变节在 MiniDumpNormal 里没有,得从文件读。
BOOL CALLBACK readMem(HANDLE, DWORD64 addr, PVOID buf, DWORD size,
                      LPDWORD done)
{
    if (done) *done = 0;
    // 64 位内存流:描述符在前,数据按序拼在 BaseRva 之后。
    if (g_mem64) {
        ULONG64 off = g_mem64->BaseRva;
        for (ULONG64 i = 0; i < g_mem64->NumberOfMemoryRanges; ++i) {
            MINIDUMP_MEMORY_DESCRIPTOR64& d = g_mem64->MemoryRanges[i];
            if (addr >= d.StartOfMemoryRange &&
                addr + size <= d.StartOfMemoryRange + d.DataSize) {
                memcpy(buf, g_dump + off + (addr - d.StartOfMemoryRange),
                       size);
                if (done) *done = size;
                return TRUE;
            }
            off += d.DataSize;
        }
    }
    // 32 位内存流:每个描述符自带 Rva。
    if (g_mem) {
        for (ULONG i = 0; i < g_mem->NumberOfMemoryRanges; ++i) {
            MINIDUMP_MEMORY_DESCRIPTOR& d = g_mem->MemoryRanges[i];
            if (addr >= d.StartOfMemoryRange &&
                addr + size <= d.StartOfMemoryRange + d.Memory.DataSize) {
                memcpy(buf,
                       g_dump + d.Memory.Rva + (addr - d.StartOfMemoryRange),
                       size);
                if (done) *done = size;
                return TRUE;
            }
        }
    }
    // 回退:地址落在某个已映射模块的镜像范围内 → 从磁盘文件读。
    ModInfo* m = modAt(addr);
    if (m && m->file) {
        DWORD avail = 0;
        BYTE* p = fileAtRva(m, (DWORD)(addr - m->base), &avail);
        if (p && avail >= size) {
            memcpy(buf, p, size);
            if (done) *done = size;
            return TRUE;
        }
    }
    return FALSE;
}

// StackWalk64 的函数表查询回调:对地址 addr,从其所属模块文件的 .pdata 里
// 二分查出覆盖它的 RUNTIME_FUNCTION,返回指向(映射文件内)该结构的指针。
// 返回 nullptr 时 StackWalk64 按叶子函数处理(返回地址 = *RSP)。
PVOID CALLBACK funcTableAccess(HANDLE, DWORD64 addr)
{
    ModInfo* m = modAt(addr);
    if (!m || !m->file || !m->pdataSize) return nullptr;
    DWORD avail = 0;
    BYTE* pd = fileAtRva(m, m->pdataRva, &avail);
    if (!pd) return nullptr;
    DWORD bytes = m->pdataSize < avail ? m->pdataSize : avail;
    DWORD n = bytes / (DWORD)sizeof(RUNTIME_FUNCTION);
    RUNTIME_FUNCTION* rf = (RUNTIME_FUNCTION*)pd;
    DWORD target = (DWORD)(addr - m->base);
    // .pdata 按 BeginAddress 升序,二分查找。
    int lo = 0, hi = (int)n - 1;
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        if (target < rf[mid].BeginAddress)      hi = mid - 1;
        else if (target >= rf[mid].EndAddress)  lo = mid + 1;
        else return &rf[mid];
    }
    return nullptr;
}

// StackWalk64 的模块基址回调。
DWORD64 CALLBACK getModuleBase(HANDLE, DWORD64 addr)
{
    ModInfo* m = modAt(addr);
    return m ? m->base : 0;
}

// 走一个线程的栈,逐帧打印 FRAME 行。
void walkThread(DWORD tid, const CONTEXT& ctxIn)
{
    printf("THREAD  %u %s\n", (unsigned)tid,
           tid == g_crashTid ? "crashing" : "normal");

    CONTEXT ctx = ctxIn;          // StackWalk64 会改写它,用副本
    STACKFRAME64 sf;
    ZeroMemory(&sf, sizeof(sf));
    sf.AddrPC.Offset    = ctx.Rip; sf.AddrPC.Mode    = AddrModeFlat;
    sf.AddrFrame.Offset = ctx.Rsp; sf.AddrFrame.Mode = AddrModeFlat;
    sf.AddrStack.Offset = ctx.Rsp; sf.AddrStack.Mode = AddrModeFlat;

    for (int i = 0; i < 256; ++i) {        // 256 帧封顶,防环
        if (!StackWalk64(IMAGE_FILE_MACHINE_AMD64, kProc,
                         (HANDLE)(ULONG_PTR)tid, &sf, &ctx, readMem,
                         funcTableAccess, getModuleBase, nullptr))
            break;
        if (sf.AddrPC.Offset == 0) break;

        ModInfo* m = modAt(sf.AddrPC.Offset);
        if (m) {
            ULONG64 off = sf.AddrPC.Offset - m->base;
            ULONG64 va  = m->imageBase ? m->imageBase + off : 0;
            printf("FRAME   %s +0x%llx va=0x%llx\n", m->name.c_str(),
                   (unsigned long long)off, (unsigned long long)va);
        } else {
            printf("FRAME   ??? +0x%llx va=0x0\n",
                   (unsigned long long)sf.AddrPC.Offset);
        }
    }
}

// 内存映射一个模块文件并解析 PE 头(节表、ImageBase、异常目录)。
// 成功填好 m 的 file/sections/... 并返回 true。
bool mapModuleFile(ModInfo* m, const char* path)
{
    HANDLE f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, nullptr,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    DWORD sz = GetFileSize(f, nullptr);
    HANDLE mp = (sz != INVALID_FILE_SIZE && sz > 0)
        ? CreateFileMappingA(f, nullptr, PAGE_READONLY, 0, 0, nullptr)
        : nullptr;
    BYTE* base = mp ? (BYTE*)MapViewOfFile(mp, FILE_MAP_READ, 0, 0, 0)
                    : nullptr;
    if (mp) CloseHandle(mp);
    CloseHandle(f);
    if (!base) return false;

    if (sz < sizeof(IMAGE_DOS_HEADER)) { UnmapViewOfFile(base); return false; }
    IMAGE_DOS_HEADER* dos = (IMAGE_DOS_HEADER*)base;
    if (dos->e_magic != IMAGE_DOS_SIGNATURE ||
        (DWORD)dos->e_lfanew + sizeof(IMAGE_NT_HEADERS64) > sz) {
        UnmapViewOfFile(base); return false;
    }
    IMAGE_NT_HEADERS64* nt = (IMAGE_NT_HEADERS64*)(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE ||
        nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC) {
        UnmapViewOfFile(base); return false;
    }

    m->file          = base;
    m->fileSize      = sz;
    m->imageBase     = nt->OptionalHeader.ImageBase;
    m->sizeOfHeaders = nt->OptionalHeader.SizeOfHeaders;
    m->sections      = IMAGE_FIRST_SECTION(nt);
    m->numSections   = nt->FileHeader.NumberOfSections;
    IMAGE_DATA_DIRECTORY& ex =
        nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXCEPTION];
    m->pdataRva  = ex.VirtualAddress;
    m->pdataSize = ex.Size;
    return true;
}

// 逐个搜索目录、再 System32 里按文件名找模块文件,找到则内存映射并解析,
// 供走栈时从中读 .pdata/.xdata。
void loadModules(int dirCount, char** dirs)
{
    char sysDir[MAX_PATH] = {0};
    GetSystemDirectoryA(sysDir, MAX_PATH);

    for (ULONG i = 0; i < g_modules->NumberOfModules; ++i) {
        MINIDUMP_MODULE& m = g_modules->Modules[i];
        ModInfo info;
        info.name      = baseName(dumpString(m.ModuleNameRva));
        info.base      = m.BaseOfImage;
        info.size      = m.SizeOfImage;
        info.imageBase = 0;
        info.file      = nullptr;
        info.fileSize  = 0;
        info.sections  = nullptr;
        info.numSections = 0;
        info.sizeOfHeaders = 0;
        info.pdataRva  = 0;
        info.pdataSize = 0;

        char path[MAX_PATH] = {0};
        bool found = false;
        for (int d = 0; d < dirCount && !found; ++d) {
            snprintf(path, sizeof(path), "%s\\%s", dirs[d], info.name.c_str());
            found = GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES;
        }
        if (!found) {
            snprintf(path, sizeof(path), "%s\\%s", sysDir, info.name.c_str());
            found = GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES;
        }
        if (found)
            mapModuleFile(&info, path);

        printf("MODULE  %s base=0x%llx loaded=%d\n",
               info.name.c_str(), (unsigned long long)info.base,
               info.file ? 1 : 0);
        g_mods.push_back(info);
    }
}

} // namespace

int main(int argc, char** argv)
{
    if (argc < 3) {
        printf("ERROR   用法: crash-stackwalk <crash.dmp> <搜索目录> [搜索目录...]\n");
        return 1;
    }

    // ---- 映射 .dmp ----
    HANDLE f = CreateFileA(argv[1], GENERIC_READ, FILE_SHARE_READ, nullptr,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) {
        printf("ERROR   打不开 dump: %s\n", argv[1]);
        return 1;
    }
    HANDLE mp = CreateFileMappingA(f, nullptr, PAGE_READONLY, 0, 0, nullptr);
    g_dump = mp ? (BYTE*)MapViewOfFile(mp, FILE_MAP_READ, 0, 0, 0) : nullptr;
    CloseHandle(f);
    if (!g_dump) {
        printf("ERROR   映射 dump 失败\n");
        return 1;
    }

    // ---- 架构检查:只支持 x64 ----
    MINIDUMP_SYSTEM_INFO* sys = (MINIDUMP_SYSTEM_INFO*)stream(SystemInfoStream);
    if (sys && sys->ProcessorArchitecture != PROCESSOR_ARCHITECTURE_AMD64) {
        printf("ERROR   非 x64 dump,本工具暂只支持 x64\n");
        return 1;
    }

    g_modules = (MINIDUMP_MODULE_LIST*)stream(ModuleListStream);
    g_threads = (MINIDUMP_THREAD_LIST*)stream(ThreadListStream);
    g_mem     = (MINIDUMP_MEMORY_LIST*)stream(MemoryListStream);
    g_mem64   = (MINIDUMP_MEMORY64_LIST*)stream(Memory64ListStream);
    if (!g_modules || !g_threads) {
        printf("ERROR   dump 缺模块表或线程表,可能已损坏\n");
        return 1;
    }

    MINIDUMP_EXCEPTION_STREAM* exc =
        (MINIDUMP_EXCEPTION_STREAM*)stream(ExceptionStream);
    if (exc) g_crashTid = exc->ThreadId;

    loadModules(argc - 2, argv + 2);

    // 逐线程走栈,崩溃线程排第一。
    //
    // 崩溃线程要走异常流里的 context,不能用线程表的:本作的 crash handler 是在
    // 崩溃线程自己里调 MiniDumpWriteDump 的(crashhandler.cpp,mei.ThreadId =
    // GetCurrentThreadId),线程表记下的崩溃线程 context 是「正在写 dump」那一刻、
    // 深陷 dbghelp 内部的栈;真正的崩溃现场 context 只在 MINIDUMP_EXCEPTION_STREAM
    // 的 ThreadContext 里。其余线程仍用线程表 context。
    for (int pass = 0; pass < 2; ++pass) {
        for (ULONG i = 0; i < g_threads->NumberOfThreads; ++i) {
            MINIDUMP_THREAD& t = g_threads->Threads[i];
            bool isCrash = (t.ThreadId == g_crashTid);
            if ((pass == 0) != isCrash) continue;   // 第一趟只走崩溃线程
            CONTEXT* ctx;
            if (isCrash && exc && exc->ThreadContext.Rva)
                ctx = (CONTEXT*)(g_dump + exc->ThreadContext.Rva);
            else
                ctx = (CONTEXT*)(g_dump + t.ThreadContext.Rva);
            walkThread(t.ThreadId, *ctx);
        }
    }
    return 0;
}
