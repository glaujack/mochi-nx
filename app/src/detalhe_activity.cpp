#include "detalhe_activity.hpp"
#include "componentes.hpp"
#include "favoritos.hpp"
#include "fonte.hpp"

// Degradê do banner para o branco (como o ::after do protótipo)
class DegradeBranco : public brls::Box
{
  public:
    void draw(NVGcontext* vg, float x, float y, float w, float h, brls::Style style, brls::FrameContext* ctx) override
    {
        NVGpaint p = nvgLinearGradient(vg, x, y + h * 0.2f, x, y + h, nvgRGBA(255, 255, 255, 0), nvgRGB(255, 255, 255));
        nvgBeginPath(vg);
        nvgRect(vg, x, y, w, h);
        nvgFillPaint(vg, p);
        nvgFill(vg);
    }
};

DetalheActivity::DetalheActivity(JogoRemoto jogo, int status, std::function<void()> aoBaixar, std::function<void()> aoInstalar)
    : jogo(std::move(jogo)), status(status), aoBaixar(std::move(aoBaixar)), aoInstalar(std::move(aoInstalar))
{
}

static brls::Image* iconeBotao(const std::string& arquivo)
{
    auto* i = new brls::Image();
    i->setWidth(17);
    i->setHeight(17);
    i->setScalingType(brls::ImageScalingType::FIT);
    i->setMarginRight(8);
    i->setImageFromFile(std::string(BRLS_RESOURCES) + "img/icons/" + arquivo + ".png");
    return i;
}

static CaixaFoco* botao(const std::string& rotulo, bool primario, NVGcolor cor, const std::string& icone)
{
    auto* b = new CaixaFoco();
    b->raio = 11;
    b->setAxis(brls::Axis::ROW);
    b->setAlignItems(brls::AlignItems::CENTER);
    b->setPadding(11, 22, 11, 22);
    b->setMarginRight(12);
    b->setCornerRadius(11);
    b->setBackgroundColor(primario ? nvgRGB(195, 91, 255) : nvgRGB(243, 243, 246));
    b->setFocusable(true);
    if (!icone.empty()) b->addView(iconeBotao(icone));
    b->addView(texto(rotulo, 14.5f, cor, 600));
    return b;
}

brls::View* DetalheActivity::createContentView()
{
    const JogoRemoto& j = this->jogo;
    auto* fundo = new brls::Box(brls::Axis::COLUMN);
    fundo->setBackgroundColor(nvgRGBA(255, 255, 255, 230));
    fundo->setJustifyContent(brls::JustifyContent::CENTER);
    fundo->setAlignItems(brls::AlignItems::CENTER);

    auto* modal = new brls::Box(brls::Axis::COLUMN);
    modal->setWidth(1080);
    modal->setHeight(610);
    modal->setBackgroundColor(nvgRGB(255, 255, 255));
    modal->setCornerRadius(18);
    modal->setBorderThickness(2.5f);
    modal->setBorderColor(nvgRGB(195, 91, 255));
    modal->setClipsToBounds(true);
    fundo->addView(modal);

    // Banner no topo
    auto* hero = new brls::Image();
    hero->setPositionType(brls::PositionType::ABSOLUTE);
    hero->setPositionTop(0);
    hero->setPositionLeft(0);
    hero->setWidth(1080);
    hero->setHeight(190);
    hero->setScalingType(brls::ImageScalingType::FILL);
    if (!j.bannerLocal.empty()) hero->setImageFromFile(j.bannerLocal);
    modal->addView(hero);
    auto* degrade = new DegradeBranco();
    degrade->setPositionType(brls::PositionType::ABSOLUTE);
    degrade->setPositionTop(0);
    degrade->setPositionLeft(0);
    degrade->setWidth(1080);
    degrade->setHeight(190);
    modal->addView(degrade);

    auto* voltar = new brls::Box(brls::Axis::ROW);
    voltar->setPositionType(brls::PositionType::ABSOLUTE);
    voltar->setPositionRight(22);
    voltar->setPositionTop(18);
    voltar->addView(dica("B", "Voltar"));
    modal->addView(voltar);

    // Corpo: capa + informações
    auto* corpo = new brls::Box(brls::Axis::ROW);
    corpo->setPositionType(brls::PositionType::ABSOLUTE);
    corpo->setPositionLeft(36);
    corpo->setPositionTop(84);
    auto* capa = new brls::Image();
    capa->setWidth(180);
    capa->setHeight(240);
    capa->setScalingType(brls::ImageScalingType::FILL);
    capa->setCornerRadius(12);
    if (!j.capaLocal.empty()) capa->setImageFromFile(j.capaLocal);
    corpo->addView(capa);

    auto* info = new brls::Box(brls::Axis::COLUMN);
    info->setMarginLeft(28);
    info->setMarginTop(52);
    info->setWidth(780);
    info->addView(texto(j.nome, 24, nvgRGB(10, 12, 16), 700));

    auto* meta = new brls::Box(brls::Axis::ROW);
    meta->setMarginTop(10);
    meta->setAlignItems(brls::AlignItems::CENTER);
    if (!j.nota.empty())
    {
        auto* nb = new brls::Box(brls::Axis::ROW);
        nb->setAlignItems(brls::AlignItems::CENTER);
        nb->setMarginRight(18);
        auto* est = new brls::Image();
        est->setWidth(15);
        est->setHeight(15);
        est->setScalingType(brls::ImageScalingType::FIT);
        est->setMarginRight(6);
        est->setImageFromFile(std::string(BRLS_RESOURCES) + "img/icons/estrela.png");
        nb->addView(est);
        nb->addView(texto(j.nota, 14, nvgRGB(10, 12, 16), 600));
        meta->addView(nb);
    }
    if (!j.ano.empty()) meta->addView(texto(j.ano, 14, nvgRGB(74, 78, 87), 400));
    info->addView(meta);

    auto* tags = new brls::Box(brls::Axis::ROW);
    tags->setMarginTop(10);
    for (size_t k = 0; k < j.generos.size() && k < 4; k++)
    {
        auto* t = new brls::Box(brls::Axis::ROW);
        t->setPadding(4, 11, 4, 11);
        t->setMarginRight(8);
        t->setCornerRadius(12);
        t->setBackgroundColor(nvgRGB(243, 236, 250));
        t->addView(texto(j.generos[k], 12.5f, nvgRGB(122, 53, 168), 600));
        tags->addView(t);
    }
    info->addView(tags);

    auto* botoes = new brls::Box(brls::Axis::ROW);
    botoes->setMarginTop(14);
    std::string rot = this->status == 2 ? "Instalar" : this->status == 1 ? "Na fila / baixando" : "Baixar";
    auto* bBaixar = botao(rot, true, nvgRGB(255, 255, 255), this->status == 0 ? "baixar-branco" : "");
    auto cbBaixar = this->aoBaixar, cbInstalar = this->aoInstalar;
    int st = this->status;
    bBaixar->registerClickAction([cbBaixar, cbInstalar, st](brls::View*) {
        if (st == 0 && cbBaixar) { brls::Application::popActivity(brls::TransitionAnimation::FADE, [cbBaixar]() { cbBaixar(); }); }
        else if (st == 2 && cbInstalar) { brls::Application::popActivity(brls::TransitionAnimation::FADE, [cbInstalar]() { cbInstalar(); }); }
        return true;
    });
    botoes->addView(bBaixar);
    std::string id = j.id;
    bool fav = ehFavorito(id);
    auto* bFav = botao(fav ? "Favoritado" : "Favoritar", false, nvgRGB(10, 12, 16), fav ? "coracao-ativo" : "coracao");
    bFav->registerClickAction([id, bFav](brls::View*) {
        alternarFavorito(id);
        bool f = ehFavorito(id);
        bFav->clearViews();
        bFav->addView(iconeBotao(f ? "coracao-ativo" : "coracao"));
        bFav->addView(texto(f ? "Favoritado" : "Favoritar", 14.5f, nvgRGB(10, 12, 16), 600));
        return true;
    });
    botoes->addView(bFav);
    info->addView(botoes);
    this->primeiroFoco = bBaixar;

    std::string sin = j.sinopse.empty() ? "Sem sinopse no IGDB." : j.sinopse;
    if (sin.size() > 240) { sin.resize(237); sin += "..."; }
    auto* sinopse = texto(sin, 14, nvgRGB(59, 63, 72), 400);
    sinopse->setSingleLine(false);
    sinopse->setWidth(700);
    sinopse->setHeight(66);
    sinopse->setMarginTop(14);
    info->addView(sinopse);
    corpo->addView(info);
    modal->addView(corpo);

    // Títulos semelhantes
    auto* sim = new brls::Box(brls::Axis::COLUMN);
    sim->setPositionType(brls::PositionType::ABSOLUTE);
    sim->setPositionLeft(36);
    sim->setPositionTop(378);
    auto* titulo = texto("Títulos semelhantes", 15, nvgRGB(10, 12, 16), 600);
    titulo->setMarginBottom(12);
    sim->addView(titulo);
    auto* linha = new brls::Box(brls::Axis::ROW);
    for (const auto& s : j.similares)
    {
        auto* c = new CaixaFoco();
        c->raio = 9;
        c->setAxis(brls::Axis::COLUMN);
        c->setWidth(112);
        c->setMarginRight(16);
        c->setFocusable(true);
        auto* im = new brls::Image();
        im->setWidth(112);
        im->setHeight(150);
        im->setScalingType(brls::ImageScalingType::FILL);
        im->setCornerRadius(9);
        if (!s.capaLocal.empty()) im->setImageFromFile(s.capaLocal);
        c->addView(im);
        auto* n = texto(s.nome, 12.5f, nvgRGB(74, 78, 87), 400);
        n->setMarginTop(7);
        c->addView(n);
        linha->addView(c);
    }
    sim->addView(linha);
    modal->addView(sim);

    fundo->registerAction("Voltar", brls::ControllerButton::BUTTON_B, [](brls::View*) { brls::Application::popActivity(); return true; }, true);
    return fundo;
}

void DetalheActivity::onContentAvailable()
{
    if (this->primeiroFoco) brls::Application::giveFocus(this->primeiroFoco);
}
