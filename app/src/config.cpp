#include "config.hpp"
#include "json.hpp"
#include <borealis.hpp>
#include <cstdio>
#include <fstream>
#include <sstream>
#ifdef __SWITCH__
#include <sys/stat.h>
#endif

std::string pastaDados()
{
#ifdef __SWITCH__
    return "sdmc:/config/mochi";
#else
    return ".";
#endif
}

std::string pastaDownloads()
{
#ifdef __SWITCH__
    return "sdmc:/mochi/downloads";
#else
    return "./downloads";
#endif
}

static bool lerArquivo(const std::string& caminho, std::string& saida)
{
    std::ifstream f(caminho, std::ios::binary);
    if (!f) return false;
    std::stringstream ss;
    ss << f.rdbuf();
    saida = ss.str();
    return true;
}

Config carregarConfig()
{
    Config c;
    std::string txt;
    // 1) do usuário (SD). 2) de desenvolvimento, embutida no romfs (resources/config-dev.json, fora do git)
    if (!lerArquivo(pastaDados() + "/config.json", txt) && !lerArquivo(std::string(BRLS_RESOURCES) + "config-dev.json", txt))
        return c;
    auto j = nlohmann::json::parse(txt, nullptr, false);
    if (j.is_discarded() || !j.is_object()) return c;
    auto texto = [&](const char* k) { return j.contains(k) && j[k].is_string() ? j[k].get<std::string>() : std::string(); };
    c.servidor = texto("servidor");
    while (!c.servidor.empty() && c.servidor.back() == '/') c.servidor.pop_back();
    c.token = texto("token");
    c.igdbId = texto("igdb_id");
    c.igdbSecret = texto("igdb_secret");
    return c;
}

bool salvarConfig(const Config& c)
{
#ifdef __SWITCH__
    mkdir("sdmc:/config", 0777);
    mkdir(pastaDados().c_str(), 0777);
#endif
    std::string caminho = pastaDados() + "/config.json", txt;
    nlohmann::json j = nlohmann::json::object();
    if (lerArquivo(caminho, txt))
    {
        auto lido = nlohmann::json::parse(txt, nullptr, false);
        if (lido.is_object()) j = lido;
    }
    j["servidor"] = c.servidor;
    j["token"] = c.token;
    std::ofstream f(caminho, std::ios::binary | std::ios::trunc);
    if (!f) return false;
    f << j.dump(2);
    return (bool)f;
}
