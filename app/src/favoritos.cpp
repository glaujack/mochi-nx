#include "favoritos.hpp"
#include "config.hpp"
#include <fstream>
#include <set>
#include <sys/stat.h>

static std::set<std::string> favs;
static bool carregado = false;

static std::string arquivo() { return pastaDados() + "/favoritos.txt"; }

static void carregar()
{
    if (carregado) return;
    carregado = true;
    std::ifstream f(arquivo());
    std::string l;
    while (std::getline(f, l)) if (!l.empty()) favs.insert(l);
}

bool ehFavorito(const std::string& id) { carregar(); return favs.count(id) > 0; }

void alternarFavorito(const std::string& id)
{
    carregar();
    if (!favs.erase(id)) favs.insert(id);
#ifdef __SWITCH__
    mkdir("sdmc:/config", 0777);
#endif
    mkdir(pastaDados().c_str(), 0777);
    std::ofstream f(arquivo());
    for (const auto& x : favs) f << x << "\n";
}
