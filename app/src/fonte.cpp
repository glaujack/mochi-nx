#include "fonte.hpp"

int carregarFonte(const std::string& nome, const std::string& arquivo)
{
    int f = brls::Application::getFont(nome);
    if (f < 0 && brls::Application::loadFontFromFile(nome, std::string(BRLS_RESOURCES) + "fonts_app/" + arquivo))
        f = brls::Application::getFont(nome);
    return f;
}

// peso: 400, 600 ou 700 (Inter); 0 = logo (copo copo Black Extended)
RotuloFonte* texto(const std::string& t, float tam, NVGcolor cor, int peso)
{
    auto* l = new RotuloFonte();
    l->setText(t);
    l->setFontSize(tam);
    l->setTextColor(cor);
    l->setSingleLine(true);
    if (peso == 0) l->usarFonte(carregarFonte("copo", "copocopo-BlackExtended.ttf"));
    else l->usarFonte(carregarFonte("inter" + std::to_string(peso), "Inter-" + std::to_string(peso) + ".ttf"));
    return l;
}


brls::Box* dica(const std::string& botao, const std::string& rotulo)
{
    auto* b = new brls::Box(brls::Axis::ROW);
    b->setAlignItems(brls::AlignItems::CENTER);
    b->setMarginRight(22);
    auto* c = new brls::Box(brls::Axis::ROW);
    c->setWidth(20);
    c->setHeight(20);
    c->setCornerRadius(10);
    c->setBackgroundColor(nvgRGB(238, 238, 238));
    c->setJustifyContent(brls::JustifyContent::CENTER);
    c->setAlignItems(brls::AlignItems::CENTER);
    auto* letra = texto(botao, 11, nvgRGB(51, 51, 51), 600);
    letra->setWidth(20);
    letra->setHeight(20);
    letra->setHorizontalAlign(brls::HorizontalAlign::CENTER);
    letra->setVerticalAlign(brls::VerticalAlign::CENTER);
    c->addView(letra);
    b->addView(c);
    auto* r = texto(rotulo, 13, nvgRGB(138, 141, 150), 400);
    r->setMarginLeft(6);
    b->addView(r);
    return b;
}

// Degradê branco sobre a ponta direita da fileira (os cards esmaecem)

brls::Image* icone(const char* nome)
{
    auto* i = new brls::Image();
    i->setWidth(20);
    i->setHeight(20);
    i->setScalingType(brls::ImageScalingType::FIT);
    i->setImageFromFile(std::string(BRLS_RESOURCES) + "img/icons/" + nome + ".png");
    return i;
}

// Ícone com selo numérico (downloads em andamento)
brls::Box* iconeComSelo(const char* nome, const std::string& n)
{
    auto* b = new brls::Box(brls::Axis::ROW);
    b->setWidth(20);
    b->setHeight(20);
    b->addView(icone(nome));
    auto* selo = new brls::Box(brls::Axis::ROW);
    selo->setPositionType(brls::PositionType::ABSOLUTE);
    selo->setPositionTop(-9);
    selo->setPositionLeft(10);
    selo->setWidth(17);
    selo->setHeight(17);
    selo->setCornerRadius(8.5f);
    selo->setBackgroundColor(nvgRGB(195, 91, 255));
    selo->setJustifyContent(brls::JustifyContent::CENTER);
    selo->setAlignItems(brls::AlignItems::CENTER);
    auto* num = texto(n, 10, nvgRGB(255, 255, 255), 700);
    num->setWidth(17);
    num->setHeight(17);
    num->setHorizontalAlign(brls::HorizontalAlign::CENTER);
    num->setVerticalAlign(brls::VerticalAlign::CENTER);
    selo->addView(num);
    b->addView(selo);
    return b;
}

