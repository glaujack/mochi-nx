#include "game_card.hpp"
#include "fonte.hpp"
#include <cstdio>
#include <cmath>

// Anel de progresso (círculo de 66 px com arco lilás)
class Anel : public brls::Box
{
  public:
    float frac = 0;
    void draw(NVGcontext* vg, float x, float y, float w, float h, brls::Style style, brls::FrameContext* ctx) override
    {
        float cx = x + w / 2, cy = y + h / 2, r = std::min(w, h) / 2 - 3;
        nvgBeginPath(vg);
        nvgCircle(vg, cx, cy, r);
        nvgStrokeWidth(vg, 6);
        nvgStrokeColor(vg, nvgRGB(236, 224, 246));
        nvgStroke(vg);
        if (frac > 0.005f)
        {
            nvgBeginPath(vg);
            nvgArc(vg, cx, cy, r, -NVG_PI / 2, -NVG_PI / 2 + 2 * NVG_PI * std::min(1.f, frac), NVG_CW);
            nvgStrokeWidth(vg, 6);
            nvgLineCap(vg, NVG_ROUND);
            nvgStrokeColor(vg, nvgRGB(195, 91, 255));
            nvgStroke(vg);
        }
        brls::Box::draw(vg, x, y, w, h, style, ctx);
    }
};

static const float CARD_H = 274, THUMB_W = 206, WIDE_W = 490;

GameCard::GameCard(const std::string& poster, const std::string& banner, std::vector<GameCard*>* todos, size_t indice)
    : poster(poster), banner(banner), todos(todos), indice(indice)
{
    this->setFocusable(true);
    this->setHeight(CARD_H);
    this->setWidth(THUMB_W);
    this->setMarginRight(22);
    this->setCornerRadius(14);
    this->setHighlightCornerRadius(14);
    this->setHideHighlight(true); // o anel de foco é desenhado em draw(): branco por dentro, lilás por fora (como no protótipo)

    this->image = new brls::Image();
    this->image->setGrow(1);
    this->image->setScalingType(brls::ImageScalingType::FILL);
    this->image->setCornerRadius(14);
    this->image->setImageFromFile(poster);
    this->addView(this->image);
    // Sobreposição "Baixando no Switch": fundo branco translúcido + anel com a porcentagem
    this->sobreposicao = new brls::Box(brls::Axis::COLUMN);
    this->sobreposicao->setPositionType(brls::PositionType::ABSOLUTE);
    this->sobreposicao->setPositionTop(0);
    this->sobreposicao->setPositionLeft(0);
    this->sobreposicao->setPositionRight(0);
    this->sobreposicao->setPositionBottom(0);
    this->sobreposicao->setJustifyContent(brls::JustifyContent::CENTER);
    this->sobreposicao->setAlignItems(brls::AlignItems::CENTER);
    this->sobreposicao->setBackgroundColor(nvgRGBA(255, 255, 255, 205));
    this->sobreposicao->setCornerRadius(14);
    auto* a = new Anel();
    a->setWidth(66);
    a->setHeight(66);
    a->setJustifyContent(brls::JustifyContent::CENTER);
    a->setAlignItems(brls::AlignItems::CENTER);
    this->anel = a;
    this->pct = texto("0%", 16, nvgRGB(10, 12, 16), 700);
    a->addView(this->pct);
    this->sobreposicao->addView(a);
    this->rotuloBaixando = texto("Baixando no Switch", 12.5f, nvgRGB(74, 30, 120), 600);
    this->rotuloBaixando->setMarginTop(10);
    this->sobreposicao->addView(this->rotuloBaixando);
    this->sobreposicao->setVisibility(brls::Visibility::GONE);
    this->addView(this->sobreposicao);

    // Botão "Instalar" na base do card focado quando o download terminou
    auto* faixa = new brls::Box(brls::Axis::ROW);
    faixa->setPositionType(brls::PositionType::ABSOLUTE);
    faixa->setPositionLeft(0);
    faixa->setPositionRight(0);
    faixa->setPositionBottom(16);
    faixa->setJustifyContent(brls::JustifyContent::CENTER);
    this->botaoInstalar = faixa;
    auto* pilula = new brls::Box(brls::Axis::ROW);
    pilula->setAlignItems(brls::AlignItems::CENTER);
    pilula->setPadding(10, 22, 10, 22);
    pilula->setCornerRadius(12);
    pilula->setBackgroundColor(nvgRGB(195, 91, 255));
    auto* ic = new brls::Image();
    ic->setWidth(16);
    ic->setHeight(16);
    ic->setScalingType(brls::ImageScalingType::FIT);
    ic->setMarginRight(8);
    ic->setImageFromFile(std::string(BRLS_RESOURCES) + "img/icons/baixar-branco.png");
    pilula->addView(ic);
    pilula->addView(texto("Instalar", 14, nvgRGB(255, 255, 255), 600));
    faixa->addView(pilula);
    faixa->setVisibility(brls::Visibility::GONE);
    this->addView(faixa);

    this->registerClickAction([this](brls::View*) { if (this->aoSelecionar) this->aoSelecionar(); return true; });
}

void GameCard::setEstado(int s, float fracao, bool pausado)
{
    this->status = s;
    bool baixando = s == 1;
    this->sobreposicao->setVisibility(baixando ? brls::Visibility::VISIBLE : brls::Visibility::GONE);
    if (baixando)
    {
        this->rotuloBaixando->setText(pausado ? "Pausado" : "Baixando no Switch");
        static_cast<Anel*>(this->anel)->frac = fracao;
        char t[16];
        snprintf(t, sizeof t, "%d%%", (int)(fracao * 100));
        this->pct->setText(t);
    }
    this->atualizarBotao();
}

void GameCard::atualizarBotao()
{
    this->botaoInstalar->setVisibility(this->status == 2 && this->comFoco ? brls::Visibility::VISIBLE : brls::Visibility::GONE);
}

void GameCard::onFocusGained()
{
    brls::Box::onFocusGained();
    this->comFoco = true;
    this->atualizarBotao();
    if (!this->banner.empty())
    {
        this->setWidth(WIDE_W);
        this->image->setImageFromFile(this->banner);
    }
}

void GameCard::onFocusLost()
{
    brls::Box::onFocusLost();
    this->comFoco = false;
    this->atualizarBotao();
    this->setWidth(THUMB_W);
    this->image->setImageFromFile(this->poster);
}

brls::View* GameCard::getNextFocus(brls::FocusDirection direction, brls::View* currentView)
{
    if (direction == brls::FocusDirection::RIGHT && this->indice + 1 < this->todos->size())
    {
        this->setVisibility(brls::Visibility::GONE); // o anterior some, o próximo vira o primeiro
        return (*this->todos)[this->indice + 1];
    }
    if (direction == brls::FocusDirection::LEFT && this->indice > 0)
    {
        GameCard* anterior = (*this->todos)[this->indice - 1];
        anterior->setVisibility(brls::Visibility::VISIBLE);
        return anterior;
    }
    return brls::Box::getNextFocus(direction, currentView);
}

void GameCard::draw(NVGcontext* vg, float x, float y, float w, float h, brls::Style style, brls::FrameContext* ctx)
{
    brls::Box::draw(vg, x, y, w, h, style, ctx);
    if (!this->comFoco) return;
    // box-shadow: 0 0 0 2px #fff, 0 0 0 5px lilás
    const float R = 14;
    nvgBeginPath(vg);
    nvgRoundedRect(vg, x - 3.5f, y - 3.5f, w + 7, h + 7, R + 3.5f);
    nvgStrokeWidth(vg, 3);
    nvgStrokeColor(vg, nvgRGB(195, 91, 255));
    nvgStroke(vg);
    nvgBeginPath(vg);
    nvgRoundedRect(vg, x - 1, y - 1, w + 2, h + 2, R + 1);
    nvgStrokeWidth(vg, 2);
    nvgStrokeColor(vg, nvgRGB(255, 255, 255));
    nvgStroke(vg);
}
