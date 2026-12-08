#pragma once
#include <borealis.hpp>

// Caixa focável com anel branco por dentro e lilás por fora (igual ao card da Home e às opções dos modais do protótipo)
class CaixaFoco : public brls::Box
{
  public:
    float raio = 12;
    bool comFoco = false;
    CaixaFoco()
    {
        this->setHideHighlight(true);
    }
    void onFocusGained() override { brls::Box::onFocusGained(); comFoco = true; }
    void onFocusLost() override { brls::Box::onFocusLost(); comFoco = false; }
    void draw(NVGcontext* vg, float x, float y, float w, float h, brls::Style style, brls::FrameContext* ctx) override
    {
        brls::Box::draw(vg, x, y, w, h, style, ctx);
        if (!comFoco) return;
        nvgBeginPath(vg);
        nvgRoundedRect(vg, x - 3.5f, y - 3.5f, w + 7, h + 7, raio + 3.5f);
        nvgStrokeWidth(vg, 3);
        nvgStrokeColor(vg, nvgRGB(195, 91, 255));
        nvgStroke(vg);
        nvgBeginPath(vg);
        nvgRoundedRect(vg, x - 1, y - 1, w + 2, h + 2, raio + 1);
        nvgStrokeWidth(vg, 2);
        nvgStrokeColor(vg, nvgRGB(255, 255, 255));
        nvgStroke(vg);
    }
};
