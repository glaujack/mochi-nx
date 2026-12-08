#include "armazenamento.hpp"
#ifdef __SWITCH__
#include <sys/statvfs.h>
#include <switch.h>
#endif

Espaco espacoCartaoSD()
{
    Espaco e;
#ifdef __SWITCH__
    struct statvfs s;
    if (statvfs("sdmc:/", &s) == 0)
    {
        e.livre = (double)s.f_bavail * s.f_frsize;
        e.total = (double)s.f_blocks * s.f_frsize;
    }
#else
    e.livre = 98.4e9; e.total = 256e9; // valores de exemplo no Mac
#endif
    return e;
}

Espaco espacoMemoriaInterna()
{
    Espaco e;
#ifdef __SWITCH__
    static bool ns = false;
    if (!ns) ns = R_SUCCEEDED(nsInitialize());
    if (ns)
    {
        s64 livre = 0, total = 0;
        if (R_SUCCEEDED(nsGetFreeSpaceSize(NcmStorageId_BuiltInUser, &livre)) && R_SUCCEEDED(nsGetTotalSpaceSize(NcmStorageId_BuiltInUser, &total)))
        {
            e.livre = (double)livre;
            e.total = (double)total;
        }
    }
#else
    e.livre = 12.1e9; e.total = 29.1e9;
#endif
    return e;
}
