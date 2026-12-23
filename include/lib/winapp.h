#ifndef LIB_WINAPP_H_
#define LIB_WINAPP_H_

#include    <x86.h>
#include    <cpu.h>
#include    <fpu.h>
#include    <lib/memmap.h>
#include    <map>
#include    <string>
#include    <unordered_map>
#include    <SDL3/SDL.h>

namespace win32
{

class WinApplication;
class Mutex;
class RegistryValue;

typedef void (*MethodPtr)(WinApplication* application, x86::CPU& cpu);

struct Method
{
    std::string name;
    MethodPtr method;
    /* diagnosis (profile): calls and time spent inside, counted by dynamic_call */
    mutable uint64_t calls = 0;
    mutable uint64_t ticks = 0;

    void operator()(WinApplication* application, x86::CPU& cpu) const
    {
        method(application, cpu);
    }
};

class GenericResource
{
    friend class WinApplication;
public:
    virtual ~GenericResource();
    x86::reg32 getResourceIndex() const;

protected:
    GenericResource();

    void setResourceIndex(x86::reg32 resourceIndex);

protected:
    x86::reg32  m_resourceIndex;
};

template< typename T >
class Packed
{
public:
    explicit Packed(x86::reg32 value = 0) : m_ptr(value) {}
    operator x86::reg32() const             { return m_ptr; }

private:
    x86::reg32  m_ptr;
};

template< typename T >
struct MemoryAccessor
{
    friend class WinApplication;
private:
    MemoryAccessor(x86::reg8* address) : address(address) {}
    x86::reg8* address;

public:
    MemoryAccessor(const MemoryAccessor& other) = default;
    MemoryAccessor& operator=(const MemoryAccessor& other)
    {
        if (this != &other)
        {
            T value = other;
            memcpy(address, &value, sizeof(T));
        }
        return *this;
    }
    operator T() const { T result; memcpy(&result, address, sizeof(T)); return result; }
    MemoryAccessor& operator=(T value) { memcpy(address, &value, sizeof(T)); return *this; }
    T operator-=(T value) { T result = *this; result -= value; memcpy(address, &result, sizeof(T)); return result; }
    T operator+=(T value) { T result = *this; result += value; memcpy(address, &result, sizeof(T)); return result; }
    T operator|=(T value) { T result = *this; result |= value; memcpy(address, &result, sizeof(T)); return result; }
    T operator&=(T value) { T result = *this; result &= value; memcpy(address, &result, sizeof(T)); return result; }
    T operator^=(T value) { T result = *this; result ^= value; memcpy(address, &result, sizeof(T)); return result; }
    T operator>>=(T value) { T result = *this; result >>= value; memcpy(address, &result, sizeof(T)); return result; }
    T operator<<=(T value) { T result = *this; result <<= value; memcpy(address, &result, sizeof(T)); return result; }
    T operator++(int) { T result = *this; T newValue = result; newValue++; memcpy(address, &newValue, sizeof(T)); return result; }
    T operator--(int) { T result = *this; T newValue = result; newValue--; memcpy(address, &newValue, sizeof(T)); return result; }
    T operator++() { T result = *this; T newValue = result; newValue++; memcpy(address, &newValue, sizeof(T)); return newValue; }
    T operator--() { T result = *this; T newValue = result; newValue--; memcpy(address, &newValue, sizeof(T)); return newValue; }
    T* operator&() { return reinterpret_cast<T*>(address); }
};

template<>
struct MemoryAccessor<x86::IEEEf80>
{
    friend class WinApplication;
private:
    MemoryAccessor(x86::reg8* address) : address(address) {}
    x86::reg8* address;

public:
    MemoryAccessor(const MemoryAccessor& other) = default;
    MemoryAccessor& operator=(const MemoryAccessor& other) = delete;
    operator x86::Float() const { x86::IEEEf80Data result; memcpy(&result, address, sizeof(x86::IEEEf80Data)); return double(x86::IEEEf80(result)); }
    operator x86::IEEEf80() const { x86::IEEEf80Data result; memcpy(&result, address, sizeof(x86::IEEEf80Data)); return x86::IEEEf80(result); }
    MemoryAccessor& operator=(x86::Float value) { x86::IEEEf80 f80value(value); memcpy(address, &f80value.data, sizeof(x86::IEEEf80Data)); return *this; }
    MemoryAccessor& operator=(x86::IEEEf80 value) { memcpy(address, &value.data, sizeof(x86::IEEEf80Data)); return *this; }
};

template<>
struct MemoryAccessor<void>
{
    friend class WinApplication;
private:
    MemoryAccessor(x86::reg8* address) : address(address) {}
    x86::reg8* address;

public:
    MemoryAccessor(const MemoryAccessor& other) = default;
    MemoryAccessor& operator=(const MemoryAccessor& other) = delete;
    void* operator&() { return reinterpret_cast<void*>(address); }
};

template<>
struct MemoryAccessor<const void>
{
    friend class WinApplication;
private:
    MemoryAccessor(x86::reg8* address) : address(address) {}
    x86::reg8* address;

public:
    MemoryAccessor(const MemoryAccessor& other) = default;
    MemoryAccessor& operator=(const MemoryAccessor& other) = delete;
    const void* operator&() { return reinterpret_cast<const void*>(address); }
};

class WinApplication
{
public:
    GenericResource* getResource(x86::reg32 resource);
    void freeResource(x86::reg32 resource);
    x86::reg32 allocateResource(GenericResource* resource);
    x86::reg32 getAppName() const { return m_appName->getBlockStart(); }
    x86::reg32 getAppNameW() const { return m_appNameW->getBlockStart(); }
    x86::reg32 getEnv() const { return m_env->getBlockStart(); }
    char* getAppNameRaw() { return &getMemory<char>(m_appName->getBlockStart()); }

    void addRegistryKey(x86::reg32 root, const char* keyname, const char* valuename, RegistryValue* value);

    template< typename T >
    inline MemoryAccessor<T> getMemory(x86::reg32 address) { return MemoryAccessor<T>{m_memory + address}; }

    void registerMethod(x86::reg32 pointer, Method method);

    int runThread(x86::CPU& cpu, x86::reg32 entryPoint, x86::reg32 parameter = 0, bool threadLock = true);

    void lockContext(const x86::CPU& cpu);
    void unlockContext(const x86::CPU& cpu);
    void unmarkContext(const x86::CPU& cpu);

    void terminate();

public:
    inline void dynamic_call(uint32_t address, x86::CPU& cpu)
    {
        std::unordered_map<x86::reg32, Method>::const_iterator it = m_methods.find(address-0x400000);
        if (it == m_methods.end())
        {
            /* the guest called a function pointer we know nothing about: skip the call instead of crashing */
            SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "call to unknown address 0x%08x ignored (esp=0x%08x, returns to 0x%08x, stack 0x%08x 0x%08x 0x%08x)",
                         (unsigned) address, (unsigned) cpu.esp, (unsigned) getMemory<x86::reg32>(cpu.esp),
                         (unsigned) getMemory<x86::reg32>(cpu.esp + 4), (unsigned) getMemory<x86::reg32>(cpu.esp + 8),
                         (unsigned) getMemory<x86::reg32>(cpu.esp + 12));
            cpu.eax = 0;
            cpu.esp += 4; /* drop the return address pushed by the caller */
            return;
        }
        const win32::Method& m = it->second;
        traceCall(m, cpu);
        const uint64_t start = SDL_GetPerformanceCounter();
        m(this, cpu);
        __atomic_fetch_add(&m.calls, 1, __ATOMIC_RELAXED);
        __atomic_fetch_add(&m.ticks, SDL_GetPerformanceCounter() - start, __ATOMIC_RELAXED);
    }

    /* diagnosis (profile): every generated guest function counts its calls (generator option profile_functions) */
    static uint32_t s_entryCounts[0xc8000 >> 2];
    static inline void profileEntry(x86::reg32 address)
    {
        const x86::reg32 i = (address - 0x400000) >> 2;
        if (i < (0xc8000 >> 2))
            __atomic_fetch_add(&s_entryCounts[i], 1, __ATOMIC_RELAXED);
    }
    /* logs the API functions and callbacks with the most time and the guest functions with the most calls since
       the last report ("profile:" lines) */
    static void profileReport();
    /* time the calling thread waited for the game lock since the last call, and its longest wait */
    static void takeLockWait(uint64_t& totalNs, uint64_t& longestNs, x86::reg32& longestOwner);

    /* diagnosis: the first calls of every API function and callback, with the thread and the first arguments */
    void traceCall(const win32::Method& m, x86::CPU& cpu);

    /* diagnosis: entry of a guest function the generator was asked to trace (trace_functions), with the
       registers, the return address and the guest variables given with setTraceWatch */
    void traceEntry(x86::reg32 address, x86::CPU& cpu);
    static void setTraceWatch(const std::vector<x86::reg32>& addresses);

protected:
    WinApplication(const char* appName, x86::reg32 baseAddress, const std::vector<Section>& sections);
    ~WinApplication();

    x86::reg32 allocateResourceFixed(GenericResource *resource, x86::reg32 fixedHandle);

private:
    x86::reg8*                              m_memory;
    MemMap*                                 m_appName;
    MemMap*                                 m_appNameW;
    MemMap*                                 m_env;
    std::map<x86::reg32, GenericResource*>  m_resources;
    Mutex*                                  m_executionContext;
    Mutex*                                  m_resourceContext;

protected:
    std::unordered_map<x86::reg32, Method>  m_methods;
    x86::CPU                                m_cpu;
};

class LockContext
{
public:
    LockContext(WinApplication& app, const x86::CPU& cpu)
        :   m_application(app)
        ,   m_cpu(cpu)
    {
        m_application.lockContext(cpu);
    }
    ~LockContext()
    {
        m_application.unlockContext(m_cpu);
    }
private:
    WinApplication& m_application;
    const x86::CPU& m_cpu;
};

}

#endif
