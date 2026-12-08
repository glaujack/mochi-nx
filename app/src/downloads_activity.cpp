#include "versao.hpp"
#include "downloads_activity.hpp"
#include "componentes.hpp"
#include "fila.hpp"
#include "fonte.hpp"
#include "home_activity.hpp"
#include "instalar_activity.hpp"
#include <cstdio>
#include <map>

static const NVGcolor LILAS_C = nvgRGB(195, 91, 255);

class Barra : public brls::Box
{
  public:
    float frac = 0;
    NVGcolor cor = nvgRGB(195, 91, 255);
    void draw(NVGcontext* vg, float x, float y, float w, float h, brls::Style style, brls::FrameContext* ctx) override
    {
        nvgBeginPath(vg);
        nvgRoundedRect(vg, x, y, w, h, h / 2);
        nvgFillColor(vg, nvgRGB(240, 230, 248));
        nvgFill(vg);
        if (frac > 0.002f)
        {
            nvgBeginPath(vg);
            nvgRoundedRect(vg, x, y, std::max(h, w * std::min(1.f, frac)), h, h / 2);
            nvgFillColor(vg, cor);
            nvgFill(vg);
        }
    }
};

// Um jogo na tela (agrupa os arquivos do mesmo jogo)
struct GrupoJogo
{
    std::string id, nome, capa;
    long long tamanho = 0, baixado = 0;
    double vel = 0;
    int arquivos = 0, prontos = 0, baixando = 0, pausados = 0, erros = 0;
    std::string erro;
};

struct Linha
{
    CaixaFoco* caixa;
    brls::Label *nome, *estagio, *tam, *numEsq, *numDir, *rotuloX;
    brls::Box* pilulas;
    Barra* barra;
    brls::Box* botao;       // "Instalar"
    std::string grupo;
};

struct DownloadsActivity::Estado
{
    brls::Box* lista = nullptr;
    brls::Label* sub = nullptr;
    brls::Label* vazio = nullptr;
    std::map<std::string, Linha> linhas;
    std::vector<std::string> ordem;
    bool vivo = true;
    bool noAr = false;               // a tela já está na hierarquia (pode receber foco)
    brls::View* focoVazio = nullptr; // alvo de foco quando a lista está vazia (garante o B)
};

static std::string tam(long long b)
{
    char t[32];
    if (b >= 1000000000LL) snprintf(t, sizeof t, "%.2f GB", b / 1e9);
    else snprintf(t, sizeof t, "%.0f MB", b / 1e6);
    std::string s = t;
    for (auto& c : s) if (c == '.') c = ',';
    return s;
}

static std::vector<GrupoJogo> agrupar(const std::vector<ItemFila>& fila)
{
    std::vector<GrupoJogo> g;
    std::map<std::string, size_t> pos;
    for (const auto& i : fila)
    {
        std::string k = i.grupo.empty() ? i.id : i.grupo;
        auto f = pos.find(k);
        if (f == pos.end()) { pos[k] = g.size(); GrupoJogo n; n.id = k; n.nome = i.nomeJogo.empty() ? i.nome : i.nomeJogo; n.capa = i.capa; g.push_back(n); f = pos.find(k); }
        auto& x = g[f->second];
        x.tamanho += i.tamanho; x.baixado += i.baixado; x.arquivos++;
        if (i.estado == "pronto") x.prontos++;
        else if (i.estado == "baixando") { x.baixando++; x.vel += i.vel; }
        else if (i.estado == "pausado") x.pausados++;
        else if (i.estado == "erro") { x.erros++; x.erro = i.erro; }
    }
    return g;
}

static void atualizar(DownloadsActivity::Estado* e);

// Botão-pílula com a tecla do controle (ex.: "X  Retomar")
static brls::Box* pilulaTecla(const char* tecla, const std::string& rotulo, brls::Label** rotuloOut)
{
    auto* b = new brls::Box(brls::Axis::ROW);
    b->setAlignItems(brls::AlignItems::CENTER);
    b->setPadding(8, 12, 8, 12);
    b->setCornerRadius(9);
    b->setBackgroundColor(nvgRGB(243, 236, 250));
    auto* t = texto(tecla, 12.5f, nvgRGB(150, 60, 220), 700);
    t->setMarginRight(7);
    b->addView(t);
    auto* r = texto(rotulo, 13, nvgRGB(10, 12, 16), 600);
    b->addView(r);
    if (rotuloOut) *rotuloOut = r;
    return b;
}

static brls::Box* barraTopo()
{
    auto* topo = new brls::Box(brls::Axis::ROW);
    topo->setPositionType(brls::PositionType::ABSOLUTE);
    topo->setPositionTop(42);
    topo->setPositionLeft(45);
    topo->setWidth(1159);
    topo->setAlignItems(brls::AlignItems::CENTER);
    auto* logo = texto("mochi", 24, LILAS_C, 0);
    logo->setMarginRight(10);
    topo->addView(logo);
    topo->addView(texto("v" MOCHI_VERSAO, 12.5f, nvgRGB(160, 160, 160), 0));
    auto* espaco = new brls::Box();
    espaco->setGrow(1);
    topo->addView(espaco);
    auto* icones = new brls::Box(brls::Axis::ROW);
    icones->setAlignItems(brls::AlignItems::CENTER);
    // o ícone de downloads fica destacado (tela atual)
    auto* atual = new brls::Box(brls::Axis::ROW);
    atual->setWidth(32);
    atual->setHeight(32);
    atual->setCornerRadius(8);
    atual->setBackgroundColor(nvgRGB(243, 236, 250));
    atual->setJustifyContent(brls::JustifyContent::CENTER);
    atual->setAlignItems(brls::AlignItems::CENTER);
    atual->addView(iconeComSelo("cloud", "3"));
    icones->addView(atual);
    for (auto* i : std::vector<brls::View*>{ icone("refresh"), icone("profile"), icone("settings") })
    {
        i->setMarginLeft(18);
        icones->addView(i);
    }
    topo->addView(icones);
    return topo;
}

brls::View* DownloadsActivity::createContentView()
{
    this->estado = new Estado();
    auto* moldura = new brls::Box(brls::Axis::COLUMN);
    moldura->setBackgroundColor(nvgRGB(0, 0, 0));
    moldura->setPadding(15, 15, 35, 16);
    auto* root = new brls::Box(brls::Axis::COLUMN);
    root->setGrow(1);
    root->setBackgroundColor(nvgRGB(255, 255, 255));
    root->setCornerRadius(14);
    root->setClipsToBounds(true);
    moldura->addView(root);

    root->addView(barraTopo());

    auto* h1 = texto("Downloads", 22, nvgRGB(10, 12, 16), 0);
    auto* hbox = new brls::Box(brls::Axis::ROW);
    hbox->setPositionType(brls::PositionType::ABSOLUTE);
    hbox->setPositionLeft(45);
    hbox->setPositionTop(108);
    hbox->addView(h1);
    root->addView(hbox);

    this->estado->sub = texto("", 14, nvgRGB(107, 111, 120), 400);
    auto* sbox = new brls::Box(brls::Axis::ROW);
    sbox->setPositionType(brls::PositionType::ABSOLUTE);
    sbox->setPositionLeft(45);
    sbox->setPositionTop(146);
    sbox->addView(this->estado->sub);
    root->addView(sbox);

    auto* scroll = new brls::ScrollingFrame();
    scroll->setPositionType(brls::PositionType::ABSOLUTE);
    scroll->setPositionLeft(41);
    scroll->setPositionTop(180);
    scroll->setWidth(1160);
    scroll->setHeight(430);
    this->estado->lista = new brls::Box(brls::Axis::COLUMN);
    this->estado->lista->setPadding(6, 4, 6, 4);
    scroll->setContentView(this->estado->lista);
    root->addView(scroll);

    this->estado->vazio = texto("Nenhum download na fila. Abra um jogo e escolha Baixar.", 15, nvgRGB(107, 111, 120), 400);
    auto* vbox = new brls::Box(brls::Axis::ROW);
    vbox->setPositionType(brls::PositionType::ABSOLUTE);
    vbox->setPositionLeft(45);
    vbox->setPositionTop(196);
    vbox->addView(this->estado->vazio);
    vbox->setFocusable(true);
    this->estado->focoVazio = vbox;
    root->addView(vbox);

    auto* dicas = new brls::Box(brls::Axis::ROW);
    dicas->setPositionType(brls::PositionType::ABSOLUTE);
    dicas->setPositionLeft(45);
    dicas->setPositionBottom(26);
    dicas->setAlignItems(brls::AlignItems::CENTER);
    dicas->addView(dica("A", "Abrir"));
    dicas->addView(dica("X", "Pausar / Retomar"));
    dicas->addView(dica("Y", "Cancelar / Remover"));
    dicas->addView(dica("B", "Voltar"));
    root->addView(dicas);

    moldura->registerAction("Voltar", brls::ControllerButton::BUTTON_B, [](brls::View*) { brls::Application::popActivity(); return true; }, true);
    atualizar(this->estado);
    return moldura;
}

static std::vector<ItemFila> itensDoGrupo(const std::string& grupo)
{
    std::vector<ItemFila> v;
    for (const auto& i : filaLer()) if ((i.grupo.empty() ? i.id : i.grupo) == grupo) v.push_back(i);
    return v;
}

static void atualizar(DownloadsActivity::Estado* e)
{
    auto grupos = agrupar(filaLer());
    bool mudou = grupos.size() != e->ordem.size();
    for (size_t i = 0; !mudou && i < grupos.size(); i++) mudou = grupos[i].id != e->ordem[i];
    if (mudou)
    {
        e->lista->clearViews();
        e->linhas.clear();
        e->ordem.clear();
        for (const auto& g : grupos)
        {
            Linha l;
            l.grupo = g.id;
            l.caixa = new CaixaFoco();
            l.caixa->raio = 12;
            l.caixa->setAxis(brls::Axis::ROW);
            l.caixa->setAlignItems(brls::AlignItems::CENTER);
            l.caixa->setHeight(96);
            l.caixa->setPadding(10, 22, 10, 10);
            l.caixa->setMarginBottom(14);
            l.caixa->setCornerRadius(12);
            l.caixa->setBorderThickness(1);
            l.caixa->setBorderColor(nvgRGB(236, 236, 241));
            l.caixa->setBackgroundColor(nvgRGB(255, 255, 255));
            l.caixa->setFocusable(true);

            auto* capa = new brls::Image();
            capa->setWidth(56);
            capa->setHeight(76);
            capa->setScalingType(brls::ImageScalingType::FILL);
            capa->setCornerRadius(7);
            capa->setMarginRight(20);
            if (!g.capa.empty()) capa->setImageFromFile(g.capa);
            l.caixa->addView(capa);

            auto* meta = new brls::Box(brls::Axis::COLUMN);
            meta->setWidth(310);
            meta->setMarginRight(20);
            l.nome = texto(g.nome, 17, nvgRGB(10, 12, 16), 600);
            meta->addView(l.nome);
            auto* est = new brls::Box(brls::Axis::ROW);
            est->setMarginTop(4);
            l.estagio = texto("", 13, nvgRGB(107, 111, 120), 400);
            l.tam = texto("", 13, LILAS_C, 600);
            l.tam->setMarginLeft(6);
            est->addView(l.estagio);
            est->addView(l.tam);
            meta->addView(est);
            l.caixa->addView(meta);

            auto* bar = new brls::Box(brls::Axis::COLUMN);
            bar->setGrow(1);
            l.barra = new Barra();
            l.barra->setHeight(8);
            bar->addView(l.barra);
            auto* nums = new brls::Box(brls::Axis::ROW);
            nums->setJustifyContent(brls::JustifyContent::SPACE_BETWEEN);
            nums->setMarginTop(7);
            l.numEsq = texto("", 12.5f, nvgRGB(107, 111, 120), 400);
            l.numDir = texto("", 12.5f, nvgRGB(107, 111, 120), 400);
            nums->addView(l.numEsq);
            nums->addView(l.numDir);
            bar->addView(nums);
            l.caixa->addView(bar);

            auto* act = new brls::Box(brls::Axis::ROW);
            act->setWidth(250);
            act->setJustifyContent(brls::JustifyContent::FLEX_END);
            act->setAlignItems(brls::AlignItems::CENTER);
            l.botao = new brls::Box(brls::Axis::ROW);
            l.botao->setPadding(10, 20, 10, 20);
            l.botao->setCornerRadius(10);
            l.botao->setBackgroundColor(LILAS_C);
            l.botao->addView(texto("Instalar", 14, nvgRGB(255, 255, 255), 600));
            l.pilulas = new brls::Box(brls::Axis::ROW);
            l.pilulas->setAlignItems(brls::AlignItems::CENTER);
            auto* px = pilulaTecla("X", "Pausar", &l.rotuloX);
            px->setMarginRight(8);
            l.pilulas->addView(px);
            l.pilulas->addView(pilulaTecla("Y", "Cancelar", nullptr));
            act->addView(l.botao);
            act->addView(l.pilulas);
            l.caixa->addView(act);

            std::string gid = g.id;
            // A: pronto -> instalar; senão abre o detalhe do jogo
            l.caixa->registerClickAction([gid](brls::View*) {
                auto itens = itensDoGrupo(gid);
                bool todosProntos = !itens.empty();
                for (const auto& i : itens) if (i.estado != "pronto") todosProntos = false;
                if (todosProntos) abrirModalInstalar(gid);
                else abrirDetalheDoJogo(gid);
                return true;
            });
            // X: pausar / retomar
            l.caixa->registerAction("Pausar", brls::ControllerButton::BUTTON_X, [gid](brls::View*) {
                auto itens = itensDoGrupo(gid);
                bool algumAtivo = false;
                for (const auto& i : itens) if (i.estado == "baixando" || i.estado == "esperando") algumAtivo = true;
                for (const auto& i : itens)
                {
                    if (algumAtivo) filaComando("pause", i.id);
                    else if (i.estado == "pausado" || i.estado == "erro") filaComando("resume", i.id);
                }
                return true;
            }, true);
            // Y: remover (cancela o que está baixando; concluído só sai da lista)
            l.caixa->registerAction("Remover", brls::ControllerButton::BUTTON_Y, [gid](brls::View*) {
                for (const auto& i : itensDoGrupo(gid)) filaComando(i.estado == "pronto" ? "remove" : "cancel", i.id);
                return true;
            }, true);
            e->lista->addView(l.caixa);
            e->linhas[g.id] = l;
            e->ordem.push_back(g.id);
        }
        if (e->noAr) brls::Application::giveFocus(e->ordem.empty() ? e->focoVazio : e->linhas[e->ordem[0]].caixa);
    }
    e->vazio->setVisibility(grupos.empty() ? brls::Visibility::VISIBLE : brls::Visibility::GONE);

    int total = (int)grupos.size(), prontos = 0;
    for (const auto& g : grupos)
    {
        bool pronto = g.prontos == g.arquivos;
        if (pronto) prontos++;
        auto f = e->linhas.find(g.id);
        if (f == e->linhas.end()) continue;
        Linha& l = f->second;
        float frac = g.tamanho > 0 ? (float)g.baixado / (float)g.tamanho : 0;
        l.barra->frac = pronto ? 1.f : frac;
        l.tam->setText(tam(g.tamanho));
        l.botao->setVisibility(pronto ? brls::Visibility::VISIBLE : brls::Visibility::GONE);
        l.pilulas->setVisibility(pronto ? brls::Visibility::GONE : brls::Visibility::VISIBLE);
        l.rotuloX->setText((g.baixando > 0 || (g.pausados == 0 && g.erros == 0)) ? "Pausar" : "Retomar");
        char t[128];
        if (pronto)
        {
            l.estagio->setText("Pronto ·");
            l.barra->cor = nvgRGB(62, 194, 122);
            l.numEsq->setText("Baixado no Switch");
            l.numDir->setText("100%");
        }
        else if (g.erros > 0)
        {
            l.estagio->setText("Erro ·");
            l.barra->cor = nvgRGB(217, 217, 224);
            l.numEsq->setText(g.erro);
            l.numDir->setText("");
        }
        else if (g.baixando > 0)
        {
            l.estagio->setText("Baixando no Switch ·");
            l.barra->cor = LILAS_C;
            snprintf(t, sizeof t, "%s de %s · %.1f MB/s", tam(g.baixado).c_str(), tam(g.tamanho).c_str(), g.vel / 1e6);
            l.numEsq->setText(t);
            int min = g.vel > 1000 ? (int)((g.tamanho - g.baixado) / g.vel / 60 + 0.5) : 0;
            snprintf(t, sizeof t, min > 0 ? "%d%% · %d min" : "%d%%", (int)(frac * 100), min);
            l.numDir->setText(t);
        }
        else if (g.pausados > 0)
        {
            l.estagio->setText("Pausado ·");
            l.barra->cor = nvgRGB(217, 217, 224);
            snprintf(t, sizeof t, "%s de %s", tam(g.baixado).c_str(), tam(g.tamanho).c_str());
            l.numEsq->setText(t);
            snprintf(t, sizeof t, "%d%%", (int)(frac * 100));
            l.numDir->setText(t);
        }
        else
        {
            l.estagio->setText("Na fila ·");
            l.barra->cor = nvgRGB(217, 217, 224);
            l.numEsq->setText("Aguardando a vez");
            l.numDir->setText("0%");
        }
    }
    char s[96];
    if (total == 0) e->sub->setText("");
    else
    {
        snprintf(s, sizeof s, "%d %s na fila", total, total == 1 ? "item" : "itens");
        std::string t = s;
        if (prontos) t += " · " + std::to_string(prontos) + (prontos == 1 ? " pronto" : " prontos") + " para instalar";
        e->sub->setText(t);
    }
}

void DownloadsActivity::onContentAvailable()
{
    auto* e = this->estado;
    e->noAr = true;
    brls::Application::giveFocus(e->ordem.empty() ? e->focoVazio : e->linhas[e->ordem[0]].caixa);
    struct Loop
    {
        static void agendar(DownloadsActivity::Estado* e)
        {
            brls::delay(1000, [e]() {
                if (!e->vivo) return;
                atualizar(e);
                agendar(e);
            });
        }
    };
    Loop::agendar(e);
}

DownloadsActivity::~DownloadsActivity()
{
    if (this->estado) this->estado->vivo = false;
}
