#include "filtros_activity.hpp"
#include "componentes.hpp"
#include "fonte.hpp"
#include <algorithm>

const std::vector<std::string> GENEROS_IGDB = { "Arcade", "Aventura", "Cartas e tabuleiro", "Corrida", "Esportes", "Estratégia", "Estratégia em tempo real",
    "Estratégia por turnos", "Hack and slash", "Indie", "Luta", "MOBA", "Música", "Pinball", "Plataforma", "Point-and-click", "Puzzle", "Quiz", "RPG",
    "Simulação", "Tática", "Tiro", "Visual novel" };

static brls::Box* fundoModal(brls::Box** modalOut, float largura)
{
    auto* fundo = new brls::Box(brls::Axis::COLUMN);
    fundo->setBackgroundColor(nvgRGBA(255, 255, 255, 230));
    fundo->setJustifyContent(brls::JustifyContent::CENTER);
    fundo->setAlignItems(brls::AlignItems::CENTER);
    auto* modal = new brls::Box(brls::Axis::COLUMN);
    modal->setWidth(largura);
    modal->setBackgroundColor(nvgRGB(255, 255, 255));
    modal->setCornerRadius(16);
    modal->setBorderThickness(2.5f);
    modal->setBorderColor(nvgRGB(195, 91, 255));
    modal->setPadding(26, 30, 24, 30);
    fundo->addView(modal);
    auto* voltar = new brls::Box(brls::Axis::ROW);
    voltar->setPositionType(brls::PositionType::ABSOLUTE);
    voltar->setPositionRight(22);
    voltar->setPositionTop(18);
    voltar->addView(dica("B", "Voltar"));
    modal->addView(voltar);
    fundo->registerAction("Voltar", brls::ControllerButton::BUTTON_B, [](brls::View*) { brls::Application::popActivity(); return true; }, true);
    *modalOut = modal;
    return fundo;
}

// ---------------- Filtrar por ----------------
ListaActivity::ListaActivity(std::string titulo, std::vector<std::string> opcoes, int atual, std::function<void(int)> aoEscolher)
    : titulo(std::move(titulo)), opcoes(std::move(opcoes)), atual(atual), aoEscolher(std::move(aoEscolher))
{
}

brls::View* ListaActivity::createContentView()
{
    brls::Box* modal;
    auto* fundo = fundoModal(&modal, 420);
    modal->addView(texto(this->titulo, 20, nvgRGB(10, 12, 16), 600));
    auto* espaco = new brls::Box();
    espaco->setHeight(14);
    modal->addView(espaco);
    for (size_t i = 0; i < this->opcoes.size(); i++)
    {
        auto* l = new CaixaFoco();
        l->raio = 10;
        l->setAxis(brls::Axis::ROW);
        l->setAlignItems(brls::AlignItems::CENTER);
        l->setPadding(11, 14, 11, 14);
        l->setMarginBottom(6);
        l->setCornerRadius(10);
        if ((int)i == this->atual) l->setBackgroundColor(nvgRGB(243, 236, 250));
        l->setFocusable(true);
        auto* chk = texto((int)i == this->atual ? "•" : "", 16, nvgRGB(195, 91, 255), 700);
        chk->setWidth(22);
        l->addView(chk);
        l->addView(texto(this->opcoes[i], 14.5f, nvgRGB(43, 47, 56), 600));
        auto cb = this->aoEscolher;
        int idx = (int)i;
        l->registerClickAction([cb, idx](brls::View*) {
            brls::Application::popActivity(brls::TransitionAnimation::FADE, [cb, idx]() { if (cb) cb(idx); });
            return true;
        });
        modal->addView(l);
        if ((int)i == this->atual || (!this->primeiroFoco && i == 0)) this->primeiroFoco = l;
    }
    return fundo;
}

void ListaActivity::onContentAvailable()
{
    if (this->primeiroFoco) brls::Application::giveFocus(this->primeiroFoco);
}

// ---------------- Gêneros ----------------
GenerosActivity::GenerosActivity(std::vector<std::string> selecionados, std::function<void(std::vector<std::string>)> aoAplicar)
    : sel(std::move(selecionados)), aoAplicar(std::move(aoAplicar))
{
}

brls::View* GenerosActivity::createContentView()
{
    brls::Box* modal;
    auto* fundo = fundoModal(&modal, 940);
    modal->addView(texto("Gêneros", 20, nvgRGB(10, 12, 16), 600));
    auto* sub = texto("Gêneros do IGDB. Escolha um ou mais: aparecem os jogos que tiverem qualquer um deles.", 14, nvgRGB(107, 111, 120), 400);
    sub->setMarginTop(4);
    sub->setMarginBottom(18);
    modal->addView(sub);

    auto* estado = new std::vector<std::string>(this->sel); // seleção em edição
    auto* contador = texto("", 13.5f, nvgRGB(107, 111, 120), 400);
    auto atualizarContador = [estado, contador]() {
        size_t n = estado->size();
        contador->setText(n == 0 ? "Nenhum selecionado (todos os jogos)" : std::to_string(n) + (n == 1 ? " selecionado" : " selecionados"));
    };

    const int COLS = 4;
    brls::Box* linha = nullptr;
    for (size_t i = 0; i < GENEROS_IGDB.size(); i++)
    {
        if (i % COLS == 0)
        {
            linha = new brls::Box(brls::Axis::ROW);
            linha->setMarginBottom(8);
            modal->addView(linha);
        }
        const std::string nome = GENEROS_IGDB[i];
        auto* g = new CaixaFoco();
        g->raio = 11;
        g->setAxis(brls::Axis::ROW);
        g->setAlignItems(brls::AlignItems::CENTER);
        g->setWidth(205);
        g->setMarginRight(8);
        g->setPadding(9, 12, 9, 12);
        g->setCornerRadius(11);
        g->setBorderThickness(1.5f);
        g->setFocusable(true);
        auto* caixa = new brls::Box(brls::Axis::ROW);
        caixa->setWidth(20);
        caixa->setHeight(20);
        caixa->setCornerRadius(6);
        caixa->setBorderThickness(2);
        caixa->setMarginRight(9);
        caixa->setJustifyContent(brls::JustifyContent::CENTER);
        caixa->setAlignItems(brls::AlignItems::CENTER);
        auto* marca = texto("", 12, nvgRGB(255, 255, 255), 700);
        caixa->addView(marca);
        g->addView(caixa);
        auto* rot = texto(nome, 13.5f, nvgRGB(43, 47, 56), 600);
        g->addView(rot);
        auto pintar = [estado, nome, g, caixa, marca]() {
            bool on = std::find(estado->begin(), estado->end(), nome) != estado->end();
            g->setBorderColor(on ? nvgRGB(195, 91, 255) : nvgRGB(236, 236, 241));
            g->setBackgroundColor(on ? nvgRGB(250, 244, 255) : nvgRGB(255, 255, 255));
            caixa->setBackgroundColor(on ? nvgRGB(195, 91, 255) : nvgRGB(255, 255, 255));
            caixa->setBorderColor(on ? nvgRGB(195, 91, 255) : nvgRGB(207, 207, 216));
            marca->setText(on ? "x" : "");
        };
        pintar();
        g->registerClickAction([estado, nome, pintar, atualizarContador](brls::View*) {
            auto it = std::find(estado->begin(), estado->end(), nome);
            if (it != estado->end()) estado->erase(it); else estado->push_back(nome);
            pintar();
            atualizarContador();
            return true;
        });
        linha->addView(g);
        if (!this->primeiroFoco) this->primeiroFoco = g;
    }
    atualizarContador();

    auto* rodape = new brls::Box(brls::Axis::ROW);
    rodape->setJustifyContent(brls::JustifyContent::SPACE_BETWEEN);
    rodape->setAlignItems(brls::AlignItems::CENTER);
    rodape->setMarginTop(10);
    rodape->addView(contador);
    auto* botoes = new brls::Box(brls::Axis::ROW);
    auto mk = [](const std::string& t, bool prim) {
        auto* b = new CaixaFoco();
        b->raio = 10;
        b->setAxis(brls::Axis::ROW);
        b->setPadding(10, 20, 10, 20);
        b->setCornerRadius(10);
        b->setMarginLeft(8);
        b->setBackgroundColor(prim ? nvgRGB(195, 91, 255) : nvgRGB(243, 243, 246));
        b->setFocusable(true);
        b->addView(texto(t, 14, prim ? nvgRGB(255, 255, 255) : nvgRGB(10, 12, 16), 600));
        return b;
    };
    auto* limpar = mk("Limpar", false);
    auto* aplicar = mk("Aplicar", true);
    auto cbLimpar = this->aoAplicar;
    limpar->registerClickAction([cbLimpar](brls::View*) {
        brls::Application::popActivity(brls::TransitionAnimation::FADE, [cbLimpar]() { if (cbLimpar) cbLimpar({}); });
        return true;
    });
    auto cb = this->aoAplicar;
    aplicar->registerClickAction([estado, cb](brls::View*) {
        auto sel = *estado;
        brls::Application::popActivity(brls::TransitionAnimation::FADE, [cb, sel]() { if (cb) cb(sel); });
        return true;
    });
    botoes->addView(limpar);
    botoes->addView(aplicar);
    rodape->addView(botoes);
    modal->addView(rodape);
    return fundo;
}

void GenerosActivity::onContentAvailable()
{
    if (this->primeiroFoco) brls::Application::giveFocus(this->primeiroFoco);
}
