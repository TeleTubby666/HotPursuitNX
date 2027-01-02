/*
 * Test builds only: everything SDL logs goes to <program>.log next to the program, together with failed assertions and,
 * after a crash, the addresses of the calling functions (relative to the image, for addr2line).
 */
#include <SDL3/SDL.h>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#ifdef _WIN32
# include <windows.h>
#else
# include <csignal>
# include <execinfo.h>
# include <unistd.h>
#endif

static FILE* s_log;

/* The showcase of NFS III looks for the pictures of every car in every frame: a file message is not repeated while it is
 * among the last ones. SDL calls logOutput with its lock held. */
static bool isRepeated(const std::string& message)
{
    static std::string s_recent[64];
    static size_t s_next;
    if (message.compare(0, 13, "opening file ") != 0 && message.compare(0, 13, "closing file ") != 0
     && message.compare(0, 20, "unable to open file ") != 0)
        return false;
    for (size_t i = 0; i < 64; ++i)
        if (s_recent[i] == message)
            return true;
    s_recent[s_next] = message;
    s_next = (s_next + 1) % 64;
    return false;
}

static void SDLCALL logOutput(void*, int, SDL_LogPriority priority, const char* message)
{
    if (isRepeated(message))
        return;
    if (s_log)
    {
        fprintf(s_log, "[%9.3f] t%llu %s%s\n", double(SDL_GetTicksNS()) / 1e9, (unsigned long long) SDL_GetCurrentThreadID(),
                priority >= SDL_LOG_PRIORITY_ERROR ? "ERROR: " : "", message);
        fflush(s_log);
    }
    /* in one piece: fprintf of MinGW writes to the console character by character, about 8 ms for a line */
    const std::string line = std::string(priority >= SDL_LOG_PRIORITY_ERROR ? "ERROR: " : "") + message + "\n";
    fwrite(line.data(), 1, line.size(), stderr);
}

void nfs2_assertFailed(const char* expression, const char* file, int line, const char* function)
{
    if (s_log)
    {
        fprintf(s_log, "ASSERTION FAILED: %s (%s:%d, %s)\n", expression, file, line, function);
        fflush(s_log);
    }
}

#ifdef _WIN32

static LONG WINAPI crashed(EXCEPTION_POINTERS* info)
{
    if (!s_log)
        return EXCEPTION_CONTINUE_SEARCH;
    const uintptr_t base = uintptr_t(GetModuleHandleA(nullptr));
    const EXCEPTION_RECORD* record = info->ExceptionRecord;
    fprintf(s_log, "CRASH: exception 0x%08lx, image+0x%llx, thread %lu\n", (unsigned long) record->ExceptionCode,
            (unsigned long long) (uintptr_t(record->ExceptionAddress) - base), (unsigned long) GetCurrentThreadId());
    if (record->NumberParameters >= 2)
        fprintf(s_log, "  access type %llu, address 0x%llx\n", (unsigned long long) record->ExceptionInformation[0],
                (unsigned long long) record->ExceptionInformation[1]);
    fflush(s_log);
    CONTEXT context = *info->ContextRecord;
    for (int depth = 0; depth < 48 && context.Rip; ++depth)
    {
        char module[MAX_PATH] = "?";
        DWORD64 imageBase = 0;
        PRUNTIME_FUNCTION function = RtlLookupFunctionEntry(context.Rip, &imageBase, nullptr);
        if (imageBase)
            GetModuleFileNameA(HMODULE(imageBase), module, sizeof(module));
        fprintf(s_log, "  #%d %s+0x%llx\n", depth, module, (unsigned long long) (context.Rip - imageBase));
        fflush(s_log);
        if (function)
        {
            void* handlerData = nullptr;
            DWORD64 frame = 0;
            RtlVirtualUnwind(UNW_FLAG_NHANDLER, imageBase, context.Rip, function, &context, &handlerData, &frame, nullptr);
        }
        else
        {
            context.Rip = *reinterpret_cast<DWORD64*>(context.Rsp);
            context.Rsp += 8;
        }
    }
    fflush(s_log);
    return EXCEPTION_CONTINUE_SEARCH;
}

#else

static void crashed(int number)
{
    if (s_log)
    {
        fprintf(s_log, "CRASH: signal %d\n", number);
        fflush(s_log);
        void* frames[48];
        backtrace_symbols_fd(frames, backtrace(frames, 48), fileno(s_log));
    }
    signal(number, SIG_DFL);
    raise(number);
}

#endif

static struct TestLog
{
    TestLog()
    {
        char path[4096] = "";
#ifdef _WIN32
        GetModuleFileNameA(nullptr, path, sizeof(path) - 1);
        std::string name(path);
        const std::string::size_type extension = name.rfind(".exe");
        if (extension != std::string::npos)
            name.erase(extension);
        SetUnhandledExceptionFilter(crashed);
#else
        const ssize_t length = readlink("/proc/self/exe", path, sizeof(path) - 1);
        std::string name(path, length > 0 ? size_t(length) : 0);
        signal(SIGSEGV, crashed);
        signal(SIGTRAP, crashed);
        signal(SIGABRT, crashed);
        signal(SIGFPE, crashed);
        signal(SIGILL, crashed);
#endif
        s_log = fopen((name + ".log").c_str(), "w");
        SDL_SetLogOutputFunction(logOutput, nullptr);
        SDL_SetLogPriorities(SDL_LOG_PRIORITY_DEBUG);
        SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION, "test build " TEST_BUILD);
    }
} s_testLog;
