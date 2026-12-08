#include "servico.hpp"
#include <cstdio>
#include <sys/stat.h>
#include <unistd.h>

bool removerServicoAntigo()
{
#ifdef __SWITCH__
    const char* base = "sdmc:/atmosphere/contents/00FF0000004D6F63";
    struct stat st;
    if (stat(base, &st) != 0) return false;
    remove("sdmc:/atmosphere/contents/00FF0000004D6F63/flags/boot2.flag");
    rmdir("sdmc:/atmosphere/contents/00FF0000004D6F63/flags");
    remove("sdmc:/atmosphere/contents/00FF0000004D6F63/exefs.nsp");
    rmdir(base);
    remove("sdmc:/config/mochi/service.log");
    remove("sdmc:/config/mochi/queue.json");
    remove("sdmc:/config/mochi/svc-test.txt");
    return true;
#else
    return false;
#endif
}
