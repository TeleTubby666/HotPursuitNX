#include <lib/file.h>
#include <cerrno>
#include <cstdio>
#include <windows.h>
namespace win32 {
GenericResource::GenericResource() {}
GenericResource::~GenericResource() {}
}
int main()
{
    win32::File::setDataDirectory("D:\\a\\HotPursuitNX\\HotPursuitNX\\data");
    for (const char* n : {"readonly", "hidden", "denied"})
    {
        std::string p = std::string(".\\Sub\\") + n + ".dat";
        printf("%s: first delete %u", n, 0u);
        { win32::File w(p.c_str(), 0x40000000u, 0, 2); printf(", write before %d", w ? 1 : 0); }
        unsigned s = win32::File::setAttributes(p.c_str(), 0x20); printf(", setAttributes %u (error %lu)", s, GetLastError());
        { win32::File w(p.c_str(), 0x40000000u, 0, 2); printf(", write after %d (error %lu, errno %d)", w ? 1 : 0, GetLastError(), errno); }
        unsigned d = win32::File::remove(p.c_str()); printf(", delete %u (error %lu)\n", d, GetLastError());
    }
}
