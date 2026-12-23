#include <string>
#include <unordered_map>
#include <mutex>
#include <atomic>
#include <lib/winapp.h>
#include <lib/mutex.h>
#include <lib/thread.h>
#include <lib/event.h>
#include <lib/library.h>
#include <lib/registry.h>
#include <winapi/types.h>
#include <SDL3/SDL.h>
#include <x86.h>

#include <winapi/dsetup.h>
#include <winapi/ddraw.h>
#include <winapi/glide2x.h>
#include <algorithm>

namespace win32
{

static x86::reg32 s_resourceIndex;
static SDL_AtomicInt s_resourceCount;

GenericResource::GenericResource()
    :   m_resourceIndex(0)
{
    SDL_AddAtomicInt(&s_resourceCount, 1);
}

GenericResource::~GenericResource()
{
    NFS2_ASSERT(m_resourceIndex == 0);
    SDL_AddAtomicInt(&s_resourceCount, -1);
}

void GenericResource::setResourceIndex(x86::reg32 resourceIndex)
{
    NFS2_ASSERT(!resourceIndex || !m_resourceIndex);
    m_resourceIndex = resourceIndex;
}

x86::reg32 GenericResource::getResourceIndex() const
{
    return m_resourceIndex;
}


/* measurement: how long threads wait for the game lock */
namespace
{
    thread_local uint64_t t_lockWaitNs = 0, t_lockWaitLongestNs = 0;
    thread_local x86::reg32 t_lockWaitLongestOwner = 0;
    std::atomic<uint64_t> s_lockWaitNs(0), s_lockWaitLongestNs(0);
    std::atomic<x86::reg32> s_lockWaitLongestWaiter(0), s_lockWaitLongestOwner(0);
}

static WinApplication* s_profileApp = nullptr;
uint32_t WinApplication::s_entryCounts[0xc8000 >> 2];

void WinApplication::profileReport()
{
    WinApplication* app = s_profileApp;
    if (!app)
        return;
    static uint64_t s_lastReport = 0;
    static std::unordered_map<const Method*, std::pair<uint64_t, uint64_t>> s_lastMethods;
    static std::vector<uint32_t> s_lastEntries(0xc8000 >> 2, 0);
    const uint64_t now = SDL_GetPerformanceCounter();
    const double freq = double(SDL_GetPerformanceFrequency());
    const double seconds = s_lastReport ? (now - s_lastReport) / freq : 0.0;
    s_lastReport = now;
    struct Row { const Method* m; uint64_t calls, ticks; };
    std::vector<Row> rows;
    for (std::unordered_map<x86::reg32, Method>::const_iterator it = app->m_methods.begin(); it != app->m_methods.end(); ++it)
    {
        const Method& m = it->second;
        const uint64_t calls = __atomic_load_n(&m.calls, __ATOMIC_RELAXED);
        const uint64_t ticks = __atomic_load_n(&m.ticks, __ATOMIC_RELAXED);
        std::pair<uint64_t, uint64_t>& last = s_lastMethods[&m];
        if (calls != last.first)
            rows.push_back(Row{&m, calls - last.first, ticks - last.second});
        last = std::make_pair(calls, ticks);
    }
    std::vector<std::pair<uint32_t, x86::reg32>> entries;
    for (x86::reg32 i = 0; i < (0xc8000 >> 2); ++i)
    {
        const uint32_t n = __atomic_load_n(&s_entryCounts[i], __ATOMIC_RELAXED);
        if (n != s_lastEntries[i])
            entries.push_back(std::make_pair(n - s_lastEntries[i], 0x400000 + (i << 2)));
        s_lastEntries[i] = n;
    }
    const uint64_t lockWaitNs = s_lockWaitNs.exchange(0, std::memory_order_relaxed);
    const uint64_t lockWaitLongestNs = s_lockWaitLongestNs.exchange(0, std::memory_order_relaxed);
    if (seconds <= 0.0)
        return;
    SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION,
                "profile: game lock: threads waited %.1f ms per second for it, longest wait %.1f ms (thread %u waited, thread %u held it)",
                lockWaitNs / 1e6 / seconds, lockWaitLongestNs / 1e6,
                unsigned(s_lockWaitLongestWaiter.load(std::memory_order_relaxed)),
                unsigned(s_lockWaitLongestOwner.load(std::memory_order_relaxed)));
    std::sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) { return a.ticks > b.ticks; });
    std::sort(entries.begin(), entries.end(), [](const std::pair<uint32_t, x86::reg32>& a, const std::pair<uint32_t, x86::reg32>& b) { return a.first > b.first; });
    std::string line;
    char buf[160];
    for (size_t i = 0; i < rows.size() && i < 14; ++i)
    {
        SDL_snprintf(buf, sizeof(buf), "%s%s %.0f/s %.1f%%", i ? ", " : "", rows[i].m->name.c_str(),
                     rows[i].calls / seconds, 100.0 * (rows[i].ticks / freq) / seconds);
        line += buf;
    }
    SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION, "profile: calls (per second, share of %.1f s inclusive): %s", seconds, line.c_str());
    line.clear();
    for (size_t i = 0; i < entries.size() && i < 20; ++i)
    {
        SDL_snprintf(buf, sizeof(buf), "%s%x %.0f/s", i ? ", " : "", (unsigned) entries[i].second, entries[i].first / seconds);
        line += buf;
    }
    SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION, "profile: busiest guest functions: %s", line.c_str());
}

WinApplication::WinApplication(const char* appName, x86::reg32 baseAddress, const std::vector<Section>& sections)
    :   m_memory(MemMap::init(baseAddress, sections))
    ,   m_appName(new MemMap(4096))
    ,   m_appNameW(new MemMap(4096))
    ,   m_env(new MemMap(4096))
    ,   m_executionContext(new Mutex("ExecutionContext"))
    ,   m_resourceContext(new Mutex("Resource"))
    ,   m_cpu{}
{
    s_profileApp = this;
    /*m_methods = new Method[sections[0].size+sections[0].baseAddress - 0x400000];
    memset(m_methods, 0, sizeof(Method)*(sections[0].size+sections[0].baseAddress - 0x400000));*/
    dsetup::s_dSetupRegistry->registerSymbols(this);
    ddraw::s_dDrawRegistry->registerSymbols(this);
    glide2x::s_glide2xRegistry->registerSymbols(this);
    Event::init();
    strcpy(&getMemory<char>(m_appName->getBlockStart()), appName);
    getMemory<char>(m_env->getBlockStart()) = 0;
    WCHAR* wchar = &getMemory<WCHAR>(m_appNameW->getBlockStart());
    *wchar++ = 0xfffe;
    for (const char* appNameW = appName; *appNameW; ++wchar, ++appNameW)
    {
        *wchar = WCHAR(*appNameW);
    }
    *wchar = 0;
    allocateResourceFixed(new RegistryKey(), HKEY_CLASSES_ROOT);
    allocateResourceFixed(new RegistryKey(), HKEY_CURRENT_USER);
    allocateResourceFixed(new RegistryKey(), HKEY_LOCAL_MACHINE);
    allocateResourceFixed(new RegistryKey(), HKEY_USERS);
    allocateResourceFixed(new RegistryKey(), HKEY_PERFORMANCE_DATA);
    allocateResourceFixed(new RegistryKey(), HKEY_PERFORMANCE_TEXT);
    allocateResourceFixed(new RegistryKey(), HKEY_PERFORMANCE_NLSTEXT);
    allocateResourceFixed(new RegistryKey(), HKEY_CURRENT_CONFIG);
    allocateResourceFixed(new RegistryKey(), HKEY_DYN_DATA);
}

WinApplication::~WinApplication()
{
    delete m_appNameW;
    delete m_appName;
    m_resourceContext->lock();
    for (std::map<x86::reg32, GenericResource*>::const_iterator it = m_resources.begin();
        it != m_resources.end();
        it = m_resources.erase(it))
    {
        it->second->setResourceIndex(0);
        delete it->second;
    }
    m_resourceContext->unlock();
    Event::fini();
    MemMap::fini();
    delete m_resourceContext;
    delete m_executionContext;
    /*delete[] m_methods;*/
    /* leftover resources at exit are harmless; do not crash while quitting */
    if (SDL_GetAtomicInt(&s_resourceCount) != 0)
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "%d resources were still allocated at exit", (int) SDL_GetAtomicInt(&s_resourceCount));
}

void WinApplication::addRegistryKey(x86::reg32 root, const char* keyname, const char* valuename, RegistryValue* value)
{
    RegistryKey* key = dynamic_cast<RegistryKey*>(getResource(root));
    NFS2_ASSERT(key);
    const char* subk = keyname;
    while (*subk)
    {
        const char* subkEnd;
        for (subkEnd = subk; *subkEnd && *subkEnd != '\\'; ++subkEnd)
            /* nothing */;
        std::string subkey = std::string(subk, subkEnd);
        RegistryKey* newkey = key->getChild(subkey);
        if (!newkey)
        {
            newkey = new RegistryKey();
            allocateResource(newkey);
            key->addChild(subkey, newkey);
        }
        key = newkey;
        subk = subkEnd;
        if (*subk) subk++;
    }
    allocateResource(value);
    key->addValue(valuename, value);
}

x86::reg32 WinApplication::allocateResourceFixed(GenericResource *resource, x86::reg32 fixedHandle)
{
    NFS2_ASSERT((fixedHandle < 0x20000) || (fixedHandle > 0x20000 + 0x30000));
    m_resourceContext->lock();
    resource->setResourceIndex(fixedHandle);
    bool inserted = m_resources.insert(std::make_pair(fixedHandle, resource)).second;
    NFS2_ASSERT(inserted);
    m_resourceContext->unlock();
    return fixedHandle;
}

x86::reg32 WinApplication::allocateResource(GenericResource *resource)
{
    m_resourceContext->lock();
    x86::reg32 resourceIndex = ++s_resourceIndex + 0x20000;
    resource->setResourceIndex(resourceIndex);
    bool inserted = m_resources.insert(std::make_pair(resourceIndex, resource)).second;
    NFS2_ASSERT(inserted);
    m_resourceContext->unlock();
    return resourceIndex;
}

GenericResource* WinApplication::getResource(x86::reg32 resource)
{
    GenericResource* result = nullptr;
    m_resourceContext->lock();
    std::map<x86::reg32, GenericResource*>::iterator it = m_resources.find(resource);
    if (it != m_resources.end())
    {
        result = it->second;
    }
    else
    {
        result = nullptr;
    }
    m_resourceContext->unlock();
    return result;
}

void WinApplication::freeResource(x86::reg32 resource)
{
    if (resource != 0xffffffff)
    {
        m_resourceContext->lock();
        std::map<x86::reg32, GenericResource*>::iterator it = m_resources.find(resource);
        NFS2_ASSERT(it != m_resources.end());
        it->second->setResourceIndex(0);
        delete it->second;
        m_resources.erase(it);
        m_resourceContext->unlock();
    }
}

void WinApplication::registerMethod(x86::reg32 pointer, Method method)
{
    NFS2_ASSERT(m_methods.find(pointer-0x400000) == m_methods.end());
    m_methods[pointer-0x400000] = method;
}

int WinApplication::runThread(x86::CPU& cpu, x86::reg32 entryPoint, x86::reg32 parameter, bool threadLock)
{
    if (!m_cpu.terminate)
    {
        win32::MemMap threadStorage(4096);
        win32::MemMap threadStack(1024 * 1024);
        cpu.init(threadStorage.getBlockStart(), entryPoint);
        getMemory<Mutex*>(cpu.efs + 8) = threadLock ? m_executionContext : nullptr;
        LockContext ctx(*this, cpu);
        cpu.esp = threadStack.getBlockStart() + threadStack.getBlockSize() - 8;
        getMemory<x86::reg32>(cpu.esp + 4) = parameter;
        getMemory<x86::reg32>(cpu.esp) = cpu.ip;
        dynamic_call(entryPoint, cpu);
        return int(cpu.eax);
    }
    else
    {
        return 0;
    }
}

void WinApplication::takeLockWait(uint64_t& totalNs, uint64_t& longestNs, x86::reg32& longestOwner)
{
    totalNs = t_lockWaitNs;
    longestNs = t_lockWaitLongestNs;
    longestOwner = t_lockWaitLongestOwner;
    t_lockWaitNs = t_lockWaitLongestNs = 0;
    t_lockWaitLongestOwner = 0;
}

void WinApplication::lockContext(const x86::CPU& cpu)
{
    Mutex* executionContext = getMemory<Mutex*>(cpu.efs + 8);
    NFS2_ASSERT(executionContext);
    if (executionContext)
    {
        const x86::reg32 owner = executionContext->owner();
        const Uint64 start = SDL_GetTicksNS();
        executionContext->lock();
        const uint64_t waited = SDL_GetTicksNS() - start;
        t_lockWaitNs += waited;
        if (waited > t_lockWaitLongestNs)
        {
            t_lockWaitLongestNs = waited;
            t_lockWaitLongestOwner = owner;
        }
        s_lockWaitNs.fetch_add(waited, std::memory_order_relaxed);
        if (waited > s_lockWaitLongestNs.load(std::memory_order_relaxed))
        {
            s_lockWaitLongestNs.store(waited, std::memory_order_relaxed);
            s_lockWaitLongestWaiter.store(Thread::currentThreadId(), std::memory_order_relaxed);
            s_lockWaitLongestOwner.store(owner, std::memory_order_relaxed);
        }
    }
}

void WinApplication::unlockContext(const x86::CPU& cpu)
{
    Mutex* executionContext = getMemory<Mutex*>(cpu.efs + 8);
    NFS2_ASSERT(executionContext);
    if (executionContext)
    {
        executionContext->unlock();
    }
}

void WinApplication::unmarkContext(const x86::CPU& cpu)
{
    Mutex* executionContext = getMemory<Mutex*>(cpu.efs + 8);
    if (executionContext)
    {
        executionContext->unlock();
        getMemory<Mutex*>(cpu.efs + 8) = nullptr;
    }
    else
    {
        NFS2_ASSERT(false);
    }
}

void WinApplication::terminate()
{
    m_cpu.terminate = true;
}


static std::vector<x86::reg32> s_traceWatch;
static std::vector<x86::reg32> s_traceWatchLast;
static std::mutex s_traceWatchLock;

/* diagnosis: log every change of a watched guest variable, with the place it was noticed */
static void checkTraceWatch(WinApplication* app, const char* where, unsigned what)
{
    if (s_traceWatch.empty())
        return;
    std::lock_guard<std::mutex> guard(s_traceWatchLock);
    if (s_traceWatchLast.size() != s_traceWatch.size())
        s_traceWatchLast.assign(s_traceWatch.size(), 0);
    for (size_t i = 0; i < s_traceWatch.size(); ++i)
    {
        x86::reg32 v = app->getMemory<x86::reg32>(s_traceWatch[i]);
        if (v != s_traceWatchLast[i])
        {
            SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION, "watch: [%x] %x -> %x, noticed at %s %x",
                        (unsigned) s_traceWatch[i], (unsigned) s_traceWatchLast[i], (unsigned) v, where, what);
            s_traceWatchLast[i] = v;
        }
    }
}

void WinApplication::traceCall(const win32::Method& m, x86::CPU& cpu)
{
    if (SDL_GetTicks() < 120000)
        checkTraceWatch(this, m.name.c_str(), (unsigned) getMemory<x86::reg32>(cpu.esp));
    static std::atomic<int> s_budget(4000);
    if (s_budget.load(std::memory_order_relaxed) <= 0)
        return;
    if (SDL_GetTicks() > 90000)    /* only the start-up; afterwards the trace costs nothing */
    {
        s_budget = 0;
        return;
    }
    static std::mutex s_lock;
    static std::unordered_map<std::string, int> s_counts;
    {
        std::lock_guard<std::mutex> guard(s_lock);
        int& n = s_counts[m.name];
        if (n >= 4)
            return;
        ++n;
    }
    --s_budget;
    SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION, "api: %s (0x%08x 0x%08x 0x%08x 0x%08x) eax=0x%x",
                m.name.c_str(), (unsigned) getMemory<x86::reg32>(cpu.esp + 4), (unsigned) getMemory<x86::reg32>(cpu.esp + 8),
                (unsigned) getMemory<x86::reg32>(cpu.esp + 12), (unsigned) getMemory<x86::reg32>(cpu.esp + 16), (unsigned) cpu.eax);
}


void WinApplication::setTraceWatch(const std::vector<x86::reg32>& addresses)
{
    s_traceWatch = addresses;
}

void WinApplication::traceEntry(x86::reg32 address, x86::CPU& cpu)
{
    checkTraceWatch(this, "enter", (unsigned) address);
    static std::atomic<int> s_budget(400);
    if (s_budget.load(std::memory_order_relaxed) <= 0)
        return;
    static std::mutex s_lock;
    static std::unordered_map<x86::reg32, int> s_counts;
    {
        std::lock_guard<std::mutex> guard(s_lock);
        int& n = s_counts[address];
        if (n >= 6)
            return;
        ++n;
    }
    --s_budget;
    char watch[256] = "";
    size_t len = 0;
    for (x86::reg32 w : s_traceWatch)
    {
        if (len + 24 >= sizeof(watch))
            break;
        len += SDL_snprintf(watch + len, sizeof(watch) - len, " [%x]=%x", (unsigned) w, (unsigned) getMemory<x86::reg32>(w));
    }
    SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION, "enter: %08x from %08x eax=%x edx=%x ebx=%x ecx=%x%s",
                (unsigned) address, (unsigned) getMemory<x86::reg32>(cpu.esp), (unsigned) cpu.eax, (unsigned) cpu.edx,
                (unsigned) cpu.ebx, (unsigned) cpu.ecx, watch);
}
}
