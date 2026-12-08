#include "fonte_computador.hpp"
#include "config.hpp"
#include "http.hpp"
#include "json.hpp"
#include <borealis.hpp>
#include <cstdio>
#include <sys/stat.h>

static std::string codificar(const std::string& s)
{
    static const char* hex = "0123456789ABCDEF";
    std::string o;
    for (unsigned char c : s)
    {
        if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~' || c == '/') o += (char)c;
        else { o += '%'; o += hex[c >> 4]; o += hex[c & 15]; }
    }
    return o;
}

std::string urlArquivo(const std::string& servidor, const std::string& token, const std::string& caminho)
{
    return servidor + "/files/" + codificar(caminho) + (token.empty() ? "" : "?token=" + codificar(token));
}

static bool existe(const std::string& p)
{
    struct stat st;
    return stat(p.c_str(), &st) == 0 && st.st_size > 0;
}

static std::string baixarImagem(const std::string& url, const std::string& destino)
{
    if (url.empty()) return "";
    if (existe(destino)) return destino;
    PedidoHttp p;
    p.url = url;
    p.arquivoDestino = destino;
    auto r = http(p);
    if (r.status == 200 && existe(destino)) return destino;
    remove(destino.c_str());
    return "";
}

ResultadoBiblioteca carregarBibliotecaComputador(const std::string& servidor, const std::string& token)
{
    ResultadoBiblioteca res;
    PedidoHttp p;
    p.url = servidor + "/library.json" + (token.empty() ? "" : "?token=" + codificar(token));
    p.timeoutSeg = 15;
    auto r = http(p);
    res.msIndice = r.ms;
    if (r.status == 401) { res.erro = "Token recusado pelo servidor"; return res; }
    if (r.status != 200) { res.erro = r.status ? "Servidor respondeu HTTP " + std::to_string(r.status) : "Sem conexão com o servidor (" + r.erro + ")"; return res; }
    auto j = nlohmann::json::parse(r.corpo, nullptr, false);
    if (j.is_discarded() || !j.contains("jogos")) { res.erro = "Resposta inválida do servidor"; return res; }
    res.pendentes = j.value("pendentes", 0);

    std::string cache = pastaDados() + "/cache";
#ifdef __SWITCH__
    mkdir("sdmc:/config", 0777); mkdir(pastaDados().c_str(), 0777);
#endif
    mkdir(cache.c_str(), 0777);

    auto str = [](const nlohmann::json& o, const char* k) { return o.contains(k) && o[k].is_string() ? o[k].get<std::string>() : std::string(); };
    for (const auto& g : j["jogos"])
    {
        JogoRemoto jr;
        jr.id = str(g, "id");
        jr.titulo = str(g, "titulo");
        jr.nome = str(g, "nome");
        if (jr.nome.empty()) jr.nome = jr.titulo;
        jr.capaUrl = str(g, "capa");
        jr.bannerUrl = str(g, "banner");
        if (g.contains("ano") && g["ano"].is_number()) jr.ano = std::to_string(g["ano"].get<int>());
        if (g.contains("nota") && g["nota"].is_number())
        {
            char t[16];
            snprintf(t, sizeof t, "%.1f", g["nota"].get<double>());
            jr.nota = t;
            for (auto& ch : jr.nota) if (ch == '.') ch = ',';
        }
        jr.sinopse = str(g, "sinopse");
        if (g.contains("generos") && g["generos"].is_array())
            for (const auto& x : g["generos"]) if (x.is_string()) jr.generos.push_back(x.get<std::string>());
        if (g.contains("popularidade") && g["popularidade"].is_number()) jr.popularidade = g["popularidade"].get<double>();
        if (g.contains("lancamento") && g["lancamento"].is_number()) jr.lancamento = g["lancamento"].get<long long>();
        if (g.contains("similares") && g["similares"].is_array())
            for (const auto& x : g["similares"]) jr.similares.push_back({ str(x, "nome"), str(x, "capa"), "" });
        jr.base = g.value("base", false);
        jr.tamanhoTotal = g.value("tamanhoTotal", 0LL);
        for (const auto& a : g["arquivos"])
        {
            ArquivoJogo f;
            f.caminho = str(a, "arquivo");
            f.tamanho = a.value("tamanho", 0LL);
            f.tipo = str(a, "tipo");
            f.versao = a.contains("versao") && a["versao"].is_number() ? a["versao"].get<int>() : -1;
            f.formato = str(a, "formato");
            jr.arquivos.push_back(f);
        }
        res.jogos.push_back(std::move(jr));
    }
    // imagens (a capa do IGDB vem de images.igdb.com, nunca do CDN da Nintendo)
    for (auto& jr : res.jogos)
    {
        jr.capaLocal = baixarImagem(jr.capaUrl, cache + "/" + jr.id + "-capa.jpg");
        jr.bannerLocal = baixarImagem(jr.bannerUrl, cache + "/" + jr.id + "-banner.jpg");
        if (jr.bannerLocal.empty()) jr.bannerLocal = jr.capaLocal;
        for (size_t k = 0; k < jr.similares.size(); k++)
            jr.similares[k].capaLocal = baixarImagem(jr.similares[k].capaUrl, cache + "/" + jr.id + "-sim" + std::to_string(k) + ".jpg");
    }
    res.ok = true;
    return res;
}
