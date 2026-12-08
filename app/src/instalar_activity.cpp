#include "instalar_activity.hpp"
#include "armazenamento.hpp"
#include "fonte.hpp"
#include "componentes.hpp"
#include "fila.hpp"
#include "instalador.hpp"
#include <cstdio>

static std::string gb(double b, bool unidade = true)
{
    char t[40];
    if (b >= 1e9) snprintf(t, sizeof t, "%.1f GB", b / 1e9);
    else snprintf(t, sizeof t, "%.0f MB", b / 1e6);
    std::string s = t;
    for (auto& c : s) if (c == '.') c = ',';
    return s;
}

// Barrinha de espaço usado
class BarraUso : public brls::Box
{
  public:
    float frac = 0;
    void draw(NVGcontext* vg, float x, float y, float w, float h, brls::Style style, brls::FrameContext* ctx) override
    {
        nvgBeginPath(vg);
        nvgRoundedRect(vg, x, y, w, h, h / 2);
        nvgFillColor(vg, nvgRGB(240, 230, 248));
        nvgFill(vg);
        if (frac > 0.002f)
        {
            nvgBeginPath(vg);
            nvgRoundedRect(vg, x, y, std::max(h, w * frac), h, h / 2);
            nvgFillColor(vg, nvgRGB(195, 91, 255));
            nvgFill(vg);
        }
    }
};

InstalarActivity::InstalarActivity(std::string nome, std::string capa, long long tamanho, int arquivos, std::function<void(int)> aoConfirmar)
    : nome(std::move(nome)), capa(std::move(capa)), tamanho(tamanho), arquivos(arquivos), aoConfirmar(std::move(aoConfirmar))
{
}

brls::View* InstalarActivity::createContentView()
{
    auto* fundo = new brls::Box(brls::Axis::COLUMN);
    fundo->setBackgroundColor(nvgRGBA(255, 255, 255, 230));
    fundo->setJustifyContent(brls::JustifyContent::CENTER);
    fundo->setAlignItems(brls::AlignItems::CENTER);

    auto* modal = new brls::Box(brls::Axis::COLUMN);
    modal->setWidth(640);
    modal->setBackgroundColor(nvgRGB(255, 255, 255));
    modal->setCornerRadius(16);
    modal->setBorderThickness(2.5f);
    modal->setBorderColor(nvgRGB(195, 91, 255));
    modal->setPadding(28, 32, 26, 32);
    fundo->addView(modal);

    // "Voltar" no canto superior direito
    auto* voltar = new brls::Box(brls::Axis::ROW);
    voltar->setPositionType(brls::PositionType::ABSOLUTE);
    voltar->setPositionRight(24);
    voltar->setPositionTop(20);
    voltar->setAlignItems(brls::AlignItems::CENTER);
    voltar->addView(dica("B", "Voltar"));
    modal->addView(voltar);

    // Cabeçalho: capa + título
    auto* quem = new brls::Box(brls::Axis::ROW);
    quem->setAlignItems(brls::AlignItems::CENTER);
    quem->setMarginBottom(22);
    auto* img = new brls::Image();
    img->setWidth(54);
    img->setHeight(72);
    img->setScalingType(brls::ImageScalingType::FILL);
    img->setCornerRadius(7);
    if (!this->capa.empty()) img->setImageFromFile(this->capa);
    img->setMarginRight(16);
    quem->addView(img);
    auto* tx = new brls::Box(brls::Axis::COLUMN);
    tx->addView(texto("Instalar " + this->nome + "?", 20, nvgRGB(10, 12, 16), 600));
    auto* sub = texto(gb((double)this->tamanho) + "  ·  " + std::to_string(this->arquivos) + (this->arquivos == 1 ? " arquivo" : " arquivos") + "  ·  baixado e pronto", 14, nvgRGB(107, 111, 120), 400);
    sub->setMarginTop(4);
    tx->addView(sub);
    quem->addView(tx);
    modal->addView(quem);

    // Opções
    auto* opcoes = new brls::Box(brls::Axis::ROW);
    Espaco esp[2] = { espacoCartaoSD(), espacoMemoriaInterna() };
    const char* nomes[2] = { "Cartão SD", "Memória interna" };
    std::vector<CaixaFoco*> caixas;
    int primeira = -1;
    for (int i = 0; i < 2; i++)
    {
        bool cabe = esp[i].total > 0 && esp[i].livre >= (double)this->tamanho;
        auto* o = new CaixaFoco();
        o->setAxis(brls::Axis::COLUMN);
        o->setGrow(1);
        o->setCornerRadius(12);
        o->setBorderThickness(1.f);
        o->setBorderColor(nvgRGB(236, 236, 241));
        o->setPadding(18, 20, 18, 20);
        o->setHighlightCornerRadius(12);
        if (i == 0) o->setMarginRight(16);
        o->addView(texto(nomes[i], 16, cabe ? nvgRGB(10, 12, 16) : nvgRGB(150, 152, 158), 600));
        std::string livre;
        if (esp[i].total <= 0) livre = "Indisponível";
        else if (!cabe) livre = "Espaço insuficiente (" + gb(esp[i].livre) + " livres)";
        else livre = gb(esp[i].livre) + " livres de " + gb(esp[i].total);
        auto* l = texto(livre, 13, cabe ? nvgRGB(107, 111, 120) : nvgRGB(192, 57, 43), 400);
        l->setMarginTop(10);
        o->addView(l);
        auto* barra = new BarraUso();
        barra->setHeight(6);
        barra->setMarginTop(8);
        barra->frac = esp[i].total > 0 ? (float)(1.0 - esp[i].livre / esp[i].total) : 0;
        o->addView(barra);
        o->setFocusable(cabe);
        if (cabe && primeira < 0) primeira = i;
        if (cabe)
        {
            o->registerClickAction([this, i](brls::View*) {
                auto cb = this->aoConfirmar;
                brls::Application::popActivity(brls::TransitionAnimation::FADE, [cb, i]() { if (cb) cb(i); });
                return true;
            });
        }
        opcoes->addView(o);
        caixas.push_back(o);
    }
    modal->addView(opcoes);

    // Rodapé
    auto* rodape = new brls::Box(brls::Axis::ROW);
    rodape->setJustifyContent(brls::JustifyContent::SPACE_BETWEEN);
    rodape->setAlignItems(brls::AlignItems::CENTER);
    rodape->setMarginTop(22);
    rodape->addView(texto("Só instala depois que você confirmar.", 13, nvgRGB(107, 111, 120), 400));
    auto* acoes = new brls::Box(brls::Axis::ROW);
    acoes->addView(dica("B", "Cancelar"));
    acoes->addView(dica("A", "Instalar"));
    rodape->addView(acoes);
    modal->addView(rodape);

    fundo->registerAction("Cancelar", brls::ControllerButton::BUTTON_B, [](brls::View*) { brls::Application::popActivity(); return true; }, true);
    if (primeira >= 0) this->primeiroFoco = caixas[primeira];
    return fundo;
}

void InstalarActivity::onContentAvailable()
{
    if (this->primeiroFoco) brls::Application::giveFocus(this->primeiroFoco);
}

void abrirModalInstalar(const std::string& grupo)
{
    long long total = 0;
    int n = 0;
    std::string nome, capa;
    std::vector<std::string> caminhos;
    for (const auto& y : filaLer())
    {
        if (y.estado != "pronto" || y.grupo != grupo) continue;
        total += y.tamanho; n++; caminhos.push_back(y.dest);
        if (nome.empty()) { nome = y.nomeJogo.empty() ? y.nome : y.nomeJogo; capa = y.capa; }
    }
    if (!n) return;
    brls::Application::pushActivity(new InstalarActivity(nome, capa, total, n, [caminhos](int destino) {
        brls::Logger::info("[instalar] destino={} arquivos={}", destino, caminhos.size());
        iniciarInstalacao(caminhos, destino);
    }));
}
