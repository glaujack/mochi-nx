#include "versao.hpp"
#include "home_activity.hpp"
#include <cstring>
#include <unistd.h>
#include "atualizacao.hpp"
#include "game_card.hpp"
#include "fonte.hpp"
#include "fila.hpp"
#include "downloads_activity.hpp"
#include "detalhe_activity.hpp"
#include "filtros_activity.hpp"
#include "fontes_activity.hpp"
#include "instalar_activity.hpp"
#include <algorithm>
#include <strings.h>
#include <sys/stat.h>
#include <sstream>
#include <chrono>
#include <thread>
#include "config.hpp"
#include "http.hpp"
#include "servico.hpp"
#include "fonte_computador.hpp"

static const NVGcolor LILAS = nvgRGB(195, 91, 255);

// Label com fonte própria (copo copo no logo, Inter no resto, como no protótipo)

static brls::Box* pilula(const std::string& titulo, const std::string& valor, bool ativa, brls::Label** valorOut = nullptr)
{
    NVGcolor base = ativa ? nvgRGB(122, 53, 168) : nvgRGB(107, 111, 120);
    auto* b = new brls::Box(brls::Axis::ROW);
    b->setAlignItems(brls::AlignItems::CENTER);
    b->setPadding(5, 14, 5, 14);
    b->setMarginRight(8);
    b->setCornerRadius(16);
    b->setFocusable(true);
    if (ativa) b->setBackgroundColor(nvgRGB(243, 236, 250));
    b->addView(texto(titulo, 14, base, 600));
    auto* v = texto(valor, 14, LILAS, 700);
    v->setMarginLeft(6);
    if (valorOut) *valorOut = v;
    b->addView(v);
    auto* seta = texto("v", 10, base, 600);
    seta->setMarginLeft(6);
    b->addView(seta);
    return b;
}

// Dica de botão do rodapé: (A) Selecionar
class Esmaecer : public brls::Box
{
  public:
    void draw(NVGcontext* vg, float x, float y, float w, float h, brls::Style style, brls::FrameContext* ctx) override
    {
        NVGpaint p = nvgLinearGradient(vg, x + 266.f, y, x + 804.f, y, nvgRGBA(255, 255, 255, 0), nvgRGBA(255, 255, 255, 255));
        nvgBeginPath(vg);
        nvgRect(vg, x, y, w, h);
        nvgFillPaint(vg, p);
        nvgFill(vg);
    }
};

// Enfileira no Mochi Service: base + último update + DLCs (a pasta de updates antigos já vem filtrada pelo servidor)
// Arquivos que o botão Baixar traz: base, o último update e as DLCs
static std::vector<const ArquivoJogo*> arquivosDoJogo(const JogoRemoto& j)
{
    const ArquivoJogo* ultimoUp = nullptr;
    for (const auto& f : j.arquivos)
        if (f.tipo == "update" && (!ultimoUp || f.versao > ultimoUp->versao)) ultimoUp = &f;
    std::vector<const ArquivoJogo*> v;
    for (const auto& f : j.arquivos)
        if (f.tipo != "update" || &f == ultimoUp) v.push_back(&f);
    return v;
}

// Nome de pasta só com ASCII: o FTP/MTP e vários leitores de cartão escondem ou estragam nomes com acento (ex.: "Pokémon" não aparecia na listagem)
static std::string semAcento(const std::string& in)
{
    static const char* latin1 = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTsaaaaaaaceeeeiiiidnooooo/ouuuuyty";   // U+00C0..U+00FF
    std::string o;
    for (size_t i = 0; i < in.size(); i++)
    {
        unsigned char c = in[i];
        if (c < 0x80) o += (char)c;
        else if (c == 0xC3 && i + 1 < in.size()) { unsigned char d = in[++i]; if (d >= 0x80 && d <= 0xBF && latin1[d - 0x80] != '/') o += latin1[d - 0x80]; }
        else if (c >= 0xC0) { while (i + 1 < in.size() && ((unsigned char)in[i + 1] & 0xC0) == 0x80) i++; }   // outros símbolos (™, ®, kanji…): descarta
    }
    return o;
}

static std::string limparNome(const std::string& n0, bool ascii)
{
    std::string n0b = ascii ? semAcento(n0) : n0, n;
    for (char c : n0b) n += (strchr("/\\:*?\"<>|", c) ? ' ' : c);
    if (ascii) { std::string r; for (char c : n) if (!(c == ' ' && !r.empty() && r.back() == ' ')) r += c; n = r; }   // junta espaços repetidos
    while (!n.empty() && (n.back() == ' ' || n.back() == '.')) n.pop_back();
    while (!n.empty() && n.front() == ' ') n.erase(n.begin());
    return n;
}

// Uma pasta por jogo: sdmc:/mochi/downloads/<Nome do jogo sem acento>/<arquivo>
static std::string pastaDoJogo(const JogoRemoto& j, bool ascii = true)
{
    std::string n = limparNome(j.nome, ascii);
    return pastaDownloads() + "/" + (n.empty() ? j.id : n);
}

static std::string destinoArquivo(const JogoRemoto& j, const ArquivoJogo& f)
{
    std::string arq = f.caminho.substr(f.caminho.rfind('/') == std::string::npos ? 0 : f.caminho.rfind('/') + 1);
    std::string novo = pastaDoJogo(j) + "/" + arq;
    // arquivos de versões antigas: soltos na raiz ou na pasta com acento/espaço duplo -> vão para a pasta nova
    std::string antiga = pastaDoJogo(j, false);
    for (const std::string& velho : { pastaDownloads() + "/" + arq, antiga + "/" + arq })
    {
        filaMigrar(velho, novo);
        filaMigrar(velho + ".part", novo + ".part");
    }
    if (antiga != pastaDoJogo(j)) rmdir(antiga.c_str());   // tira a pasta antiga se ficou vazia
    return novo;
}

static std::string rotuloArquivo(const JogoRemoto& j, const ArquivoJogo& f)
{
    return j.nome + (f.tipo == "base" ? "" : f.tipo == "update" ? " (update)" : " (DLC)");
}

static int enfileirarJogo(const Config& cfg, const JogoRemoto& j)
{
    int n = 0;
    for (const auto* f : arquivosDoJogo(j))
    {
        std::string dest = destinoArquivo(j, *f);
        if (filaArquivoCompleto(dest, f->tamanho))
            filaAdicionarPronto(rotuloArquivo(j, *f), dest, f->tamanho, j.id, j.nome, j.capaLocal);   // já baixado antes
        else
            filaEnfileirar(novoIdFila(), rotuloArquivo(j, *f), urlArquivo(cfg.servidor, cfg.token, f->caminho), dest, f->tamanho, j.id, j.nome, j.capaLocal);
        n++;
    }
    return n;
}

// Ao abrir o app a fila está vazia: reconhece o que já está no cartão SD.
// Arquivo completo -> "pronto"; download interrompido (.part) -> "pausado" (dá para retomar).
// Se o jogo tem qualquer vestígio no cartão, os arquivos que faltam entram como pausados também (para o estado do jogo ficar certo).
static void reconciliarDownloads(const std::vector<JogoRemoto>& jogos, const Config& cfg)
{
    for (const auto& j : jogos)
    {
        auto arqs = arquivosDoJogo(j);
        if (arqs.empty()) continue;
        bool algum = false;
        for (const auto* f : arqs)
        {
            std::string d = destinoArquivo(j, *f);
            if (filaArquivoCompleto(d, f->tamanho) || filaTemParcial(d)) algum = true;
        }
        if (!algum) continue;
        for (const auto* f : arqs)
        {
            std::string d = destinoArquivo(j, *f);
            if (filaArquivoCompleto(d, f->tamanho))
                filaAdicionarPronto(rotuloArquivo(j, *f), d, f->tamanho, j.id, j.nome, j.capaLocal);
            else
                filaAdicionarPausado(rotuloArquivo(j, *f), urlArquivo(cfg.servidor, cfg.token, f->caminho), d, f->tamanho, j.id, j.nome, j.capaLocal);
        }
    }
}

// ---- estado da Home: biblioteca, filtro, gêneros e fileira de cards
static std::vector<JogoRemoto> g_jogos;
static std::string g_filtro = "Populares";
static std::vector<std::string> g_gen;
static brls::Box* g_fileira = nullptr;
static std::vector<GameCard*>* g_todos = nullptr;
static brls::Label *g_valFiltro = nullptr, *g_valGen = nullptr;
static brls::Box *g_toast = nullptr, *g_vazio = nullptr;
static brls::Label *g_toastT = nullptr, *g_toastS = nullptr, *g_vazioT = nullptr, *g_vazioS = nullptr;
static int g_toastId = 0;
static int g_geracaoBib = 0;
static brls::View* g_pilulaFiltro = nullptr;
static void abrirFontes();

// Aviso passageiro escuro no canto superior direito (como o .toast do protótipo)
static void avisar(const std::string& titulo, const std::string& texto)
{
    if (!g_toast) return;
    g_toastT->setText(titulo);
    g_toastS->setText(texto);
    g_toast->setVisibility(brls::Visibility::VISIBLE);
    int id = ++g_toastId;
    brls::delay(4000, [id]() { if (id == g_toastId && g_toast) g_toast->setVisibility(brls::Visibility::GONE); });
}

// Estado vazio no centro (como o .empty do protótipo); título vazio esconde
static void mostrarVazio(const std::string& titulo, const std::string& texto)
{
    if (!g_vazio) return;
    g_vazioT->setText(titulo);
    g_vazioS->setText(texto);
    g_vazio->setVisibility(titulo.empty() ? brls::Visibility::GONE : brls::Visibility::VISIBLE);
}
static Config g_cfg;
static const std::vector<std::string> FILTROS = { "Populares", "Maior nota", "Lançamento", "A-Z" };

// 0 = não baixado, 1 = na fila / baixando, 2 = tudo pronto para instalar
static int statusJogo(const JogoRemoto& j)
{
    int n = 0, prontos = 0;
    for (const auto& x : filaLer())
        if (x.grupo == j.id) { n++; if (x.estado == "pronto") prontos++; }
    return n == 0 ? 0 : (prontos == n ? 2 : 1);
}

static void abrirDetalhe(size_t idx)
{
    JogoRemoto j = g_jogos[idx];
    brls::Application::pushActivity(new DetalheActivity(j, statusJogo(j),
        [j]() {
            int n = enfileirarJogo(g_cfg, j);
            avisar("Adicionado a Downloads", j.nome + " · " + std::to_string(n) + (n == 1 ? " arquivo" : " arquivos") + ". Aperte X para ver.");
        },
        [j]() { abrirModalInstalar(j.id); }));
}

bool abrirDetalheDoJogo(const std::string& id)
{
    for (size_t i = 0; i < g_jogos.size(); i++)
        if (g_jogos[i].id == id) { abrirDetalhe(i); return true; }
    return false;
}

static double notaNum(const JogoRemoto& j)
{
    std::string n = j.nota;
    for (auto& c : n) if (c == ',') c = '.';
    return n.empty() ? 0 : atof(n.c_str());
}

// Reconstrói a fileira conforme o filtro e os gêneros escolhidos
// Atualiza o estado visual de cada card (baixando / pronto) a partir da fila
static void atualizarCards()
{
    if (!g_todos) return;
    auto fila = filaLer();
    for (auto* c : *g_todos)
    {
        long long tot = 0, bx = 0;
        int n = 0, prontos = 0, ativos = 0;
        for (const auto& x : fila)
            if (x.grupo == c->jogoId) { n++; tot += x.tamanho; bx += x.baixado; if (x.estado == "pronto") prontos++; else if (x.estado == "baixando" || x.estado == "esperando") ativos++; }
        int st = n == 0 ? 0 : (prontos == n ? 2 : 1);
        c->setEstado(st, tot > 0 ? (float)bx / (float)tot : 0.f, st == 1 && ativos == 0);
    }
}

static void laco_cards()
{
    brls::delay(1000, []() {
        atualizarCards();
        // ao fechar um modal, se a Home ficou sem foco (os cards podem ter sido refeitos por baixo), volta para o primeiro card
        if (brls::Application::getActivitiesStack().size() <= 1 && !brls::Application::getCurrentFocus() && g_todos && !g_todos->empty())
            brls::Application::giveFocus(g_todos->front());
        laco_cards();
    });
}

static bool g_lacoOn = false;
static void reconstruirFileira()
{
    if (!g_fileira || !g_todos) return;
    std::vector<size_t> idx;
    for (size_t i = 0; i < g_jogos.size(); i++)
    {
        const auto& j = g_jogos[i];
        if (j.capaLocal.empty()) continue;
        if (!g_gen.empty())
        {
            bool tem = false;
            for (const auto& g : j.generos) if (std::find(g_gen.begin(), g_gen.end(), g) != g_gen.end()) tem = true;
            if (!tem) continue;
        }
        idx.push_back(i);
    }
    std::stable_sort(idx.begin(), idx.end(), [](size_t a, size_t b) {
        const auto &x = g_jogos[a], &y = g_jogos[b];
        if (g_filtro == "Maior nota") return notaNum(x) > notaNum(y);
        if (g_filtro == "Lançamento") return x.lancamento > y.lancamento;
        if (g_filtro == "A-Z") return strcasecmp(x.nome.c_str(), y.nome.c_str()) < 0;
        return x.popularidade > y.popularidade;
    });
    g_todos->clear();
    g_fileira->clearViews();
    size_t k = 0;
    for (size_t i : idx)
    {
        auto* c = new GameCard(g_jogos[i].capaLocal, g_jogos[i].bannerLocal, g_todos, k++);
        c->jogoId = g_jogos[i].id;
        c->aoSelecionar = [i]() {
            int st = statusJogo(g_jogos[i]);
            if (st == 1) brls::Application::pushActivity(new DownloadsActivity());   // baixando: abre a aba Downloads
            else if (st == 2) abrirModalInstalar(g_jogos[i].id);                      // pronto: modal de instalação
            else abrirDetalhe(i);
        };
        g_todos->push_back(c);
        g_fileira->addView(c);
    }
    atualizarCards();
    if (!g_lacoOn) { g_lacoOn = true; laco_cards(); }
    if (g_valFiltro) g_valFiltro->setText(g_filtro);
    if (g_valGen) g_valGen->setText(g_gen.empty() ? "Todos" : g_gen.size() == 1 ? g_gen[0] : std::to_string(g_gen.size()) + " gêneros");
    if (!g_jogos.empty()) mostrarVazio(idx.empty() ? "Nenhum jogo encontrado" : "", idx.empty() ? "Nenhum jogo da biblioteca tem os gêneros escolhidos. Toque em Gêneros para mudar." : "");
}

// Lê a configuração e (re)carrega a biblioteca do Mochi Server
static void carregarBiblioteca()
{
    Config cfg = carregarConfig();
    g_cfg = cfg;
    int geracao = ++g_geracaoBib;
    g_jogos.clear();
    if (g_fileira && g_todos) { g_todos->clear(); g_fileira->clearViews(); }
    if (cfg.servidor.empty())
    {
        mostrarVazio("Nenhum servidor configurado", "Aperte + e informe o endereço do Mochi Server.");
        return;
    }
    mostrarVazio("Carregando biblioteca…", "");
    // Procura versão nova do app no Mochi Server (só no Switch) e oferece atualizar
    brls::async([cfg]() {
        InfoAtualizacao info;
        if (existeAtualizacao(cfg, info))
            brls::sync([cfg, info]() { brls::Application::pushActivity(new AtualizarActivity(cfg, info)); });
    });
    brls::async([cfg, geracao]() {
        auto res = carregarBibliotecaComputador(cfg.servidor, cfg.token);
        // o servidor ainda está buscando capas no IGDB: tenta de novo por até ~20 s
        for (int t = 0; res.ok && res.pendentes > 0 && t < 10; t++)
        {
            std::this_thread::sleep_for(std::chrono::seconds(2));
            res = carregarBibliotecaComputador(cfg.servidor, cfg.token);
        }
        brls::Logger::info("[computador] ok={} erro={} jogos={} indice={}ms", res.ok, res.erro, res.jogos.size(), (int)res.msIndice);
        brls::sync([res, cfg, geracao]() {
            if (geracao != g_geracaoBib) return;   // o endereço mudou enquanto carregava
            if (!res.ok) { mostrarVazio("Não foi possível carregar a biblioteca", res.erro); return; }
            mostrarVazio(res.jogos.empty() ? "Nenhum jogo encontrado" : "", res.jogos.empty() ? "Coloque jogos na pasta do Mochi Server e toque em atualizar." : "");
            g_jogos = res.jogos;
            reconciliarDownloads(g_jogos, g_cfg);
            reconstruirFileira();
            // só devolve o foco à Home se não houver modal na frente (senão rouba o foco do modal)
            if (g_todos && !g_todos->empty() && brls::Application::getActivitiesStack().size() <= 1) brls::Application::giveFocus(g_todos->front());
#ifndef __SWITCH__
            if (const char* d = getenv("MOCHI_DEMO"))
            {
                std::string m = d;
                brls::delay(1500, [m]() {
                    if (m == "detalhe") abrirDetalhe(2);
                    else if (m == "generos") brls::Application::pushActivity(new GenerosActivity({ "Aventura", "RPG" }, [](std::vector<std::string>) {}));
                    else if (m == "home") { filaDemo(g_todos->front()->jogoId.c_str(), (*g_todos)[1]->jogoId.c_str(), (*g_todos)[2]->jogoId.c_str()); }
                    else if (m == "downloads") { filaDemo(); brls::Application::pushActivity(new DownloadsActivity()); }
                    else if (m == "fontes") abrirFontes();
                    else if (m == "filtro") brls::Application::pushActivity(new ListaActivity("Filtrar por", FILTROS, 0, [](int) {}));
                });
            }
#endif
            if (removerServicoAntigo()) avisar("Serviço de testes removido", "Reinicie o console quando puder.");
        });
    });
}

// Abre a tela Fontes; ao voltar, recarrega se o endereço ou o token mudaram
static void abrirFontes()
{
    brls::Application::pushActivity(new FontesActivity([]() {
        Config c = carregarConfig();
        if (c.servidor == g_cfg.servidor && c.token == g_cfg.token) return;
        if (g_pilulaFiltro) brls::Application::giveFocus(g_pilulaFiltro);   // os cards vão ser destruídos
        carregarBiblioteca();
    }));
}

brls::View* HomeActivity::createContentView()
{
    // Moldura do design: fundo preto e painel branco arredondado (16 px de margem, como no Figma)
    auto* moldura = new brls::Box(brls::Axis::COLUMN);
    moldura->setBackgroundColor(nvgRGB(0, 0, 0));
    moldura->setPadding(15, 15, 35, 16);
    auto* root = new brls::Box(brls::Axis::COLUMN);
    root->setGrow(1);
    root->setBackgroundColor(nvgRGB(255, 255, 255));
    root->setCornerRadius(14);
    root->setClipsToBounds(true);
    moldura->addView(root);

    // Topo (logo + menus à esquerda, ícones à direita)
    auto* topo = new brls::Box(brls::Axis::ROW);
    topo->setPositionType(brls::PositionType::ABSOLUTE);
    topo->setPositionTop(42);
    topo->setPositionLeft(45);
    topo->setWidth(1159);
    topo->setAlignItems(brls::AlignItems::CENTER);
    auto* logo = texto("mochi", 24, LILAS, 0);
    logo->setMarginRight(10);
    topo->addView(logo);
    auto* ver = texto("v" MOCHI_VERSAO, 12.5f, nvgRGB(160, 160, 160), 0);
    ver->setMarginRight(52);
    topo->addView(ver);
    auto* pFiltro = pilula("Filtrar por", "Populares", true, &g_valFiltro);
    auto* pGen = pilula("Gêneros", "Todos", false, &g_valGen);
    pFiltro->registerClickAction([](brls::View*) {
        int atual = (int)(std::find(FILTROS.begin(), FILTROS.end(), g_filtro) - FILTROS.begin());
        brls::Application::pushActivity(new ListaActivity("Filtrar por", FILTROS, atual, [](int i) { g_filtro = FILTROS[i]; reconstruirFileira(); }));
        return true;
    });
    pGen->registerClickAction([](brls::View*) {
        brls::Application::pushActivity(new GenerosActivity(g_gen, [](std::vector<std::string> sel) { g_gen = sel; reconstruirFileira(); }));
        return true;
    });
    topo->addView(pFiltro);
    g_pilulaFiltro = pFiltro;
    topo->addView(pGen);
    auto* espaco = new brls::Box();
    espaco->setGrow(1);
    topo->addView(espaco);
    auto* icones = new brls::Box(brls::Axis::ROW);
    icones->setAlignItems(brls::AlignItems::CENTER);
    for (auto* i : std::vector<brls::View*>{ iconeComSelo("cloud", "3"), icone("refresh"), icone("profile"), icone("settings") })
    {
        i->setMarginLeft(18);
        icones->addView(i);
    }
    topo->addView(icones);
    root->addView(topo);

    // Fileira de cards (o card em foco é sempre o primeiro visível). Preenchida pela fonte Computador.
    auto* fileira = new brls::Box(brls::Axis::ROW);
    fileira->setPositionType(brls::PositionType::ABSOLUTE);
    fileira->setPositionTop(198);
    fileira->setPositionLeft(45);
    fileira->setAlignItems(brls::AlignItems::CENTER);
    g_todos = new std::vector<GameCard*>();
    g_fileira = fileira;
    root->addView(fileira);

    auto* esmaece = new Esmaecer();
    esmaece->setPositionType(brls::PositionType::ABSOLUTE);
    esmaece->setPositionTop(141);
    esmaece->setPositionLeft(410);
    esmaece->setPositionRight(0);   // vai até a borda do painel: nada do card seguinte escapa do esmaecimento
    esmaece->setHeight(368);
    root->addView(esmaece);

    // Rodapé: dicas de botões
    auto* dicas = new brls::Box(brls::Axis::ROW);
    dicas->setPositionType(brls::PositionType::ABSOLUTE);
    dicas->setPositionLeft(45);
    dicas->setPositionBottom(26);
    dicas->setAlignItems(brls::AlignItems::CENTER);
    dicas->addView(dica("A", "Selecionar"));
    dicas->addView(dica("Y", "Buscar"));
    dicas->addView(dica("X", "Downloads"));
    dicas->addView(dica("R", "Instalados"));
    dicas->addView(dica("↑", "Menu"));
    dicas->addView(dica("+", "Fontes"));
    root->addView(dicas);

    // Aviso (toast) no canto superior direito
    g_toast = new brls::Box(brls::Axis::COLUMN);
    g_toast->setPositionType(brls::PositionType::ABSOLUTE);
    g_toast->setPositionRight(36);
    g_toast->setPositionTop(96);
    g_toast->setWidth(360);
    g_toast->setBackgroundColor(nvgRGB(10, 12, 16));
    g_toast->setCornerRadius(12);
    g_toast->setPadding(14, 18, 14, 18);
    g_toastT = texto("", 14, nvgRGB(255, 255, 255), 600);
    g_toastS = texto("", 13, nvgRGB(201, 201, 209), 400);
    g_toastS->setSingleLine(false);
    g_toastS->setWidth(324);
    g_toastS->setMarginTop(2);
    g_toast->addView(g_toastT);
    g_toast->addView(g_toastS);
    g_toast->setVisibility(brls::Visibility::GONE);
    root->addView(g_toast);

    // Estado vazio no centro
    g_vazio = new brls::Box(brls::Axis::COLUMN);
    g_vazio->setPositionType(brls::PositionType::ABSOLUTE);
    g_vazio->setPositionLeft(45);
    g_vazio->setPositionTop(290);
    g_vazio->setWidth(1148);
    g_vazio->setAlignItems(brls::AlignItems::CENTER);
    g_vazioT = texto("Carregando biblioteca…", 19, nvgRGB(10, 12, 16), 600);
    g_vazioS = texto("", 16, nvgRGB(107, 111, 120), 400);
    g_vazioS->setMarginTop(6);
    g_vazio->addView(g_vazioT);
    g_vazio->addView(g_vazioS);
    root->addView(g_vazio);

    moldura->registerAction("Fontes", brls::ControllerButton::BUTTON_START, [](brls::View*) { abrirFontes(); return true; }, true);
    moldura->registerAction("Downloads", brls::ControllerButton::BUTTON_X, [](brls::View*) { brls::Application::pushActivity(new DownloadsActivity()); return true; }, true);

    carregarBiblioteca();
    return moldura;
}
