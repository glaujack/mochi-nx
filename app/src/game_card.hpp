#pragma once
#include <borealis.hpp>
#include <string>
#include <functional>
#include <vector>

// Card de jogo: pôster 3:4 quando sem foco, banner wide quando focado.
// A navegação fica "presa" no primeiro card visível: ao ir para o lado, o card anterior é ocultado.
class GameCard : public brls::Box
{
  public:
    GameCard(const std::string& poster, const std::string& banner, std::vector<GameCard*>* todos, size_t indice);
    void onFocusGained() override;
    void onFocusLost() override;
    void draw(NVGcontext* vg, float x, float y, float w, float h, brls::Style style, brls::FrameContext* ctx) override;
    std::function<void()> aoSelecionar;
    std::string jogoId;
    // 0 = não baixado, 1 = baixando/na fila (mostra anel de progresso), 2 = pronto (botão Instalar no card focado)
    void setEstado(int status, float fracao, bool pausado = false);
    brls::View* getNextFocus(brls::FocusDirection direction, brls::View* currentView) override;

  private:
    brls::Image* image;
    std::string poster, banner;
    std::vector<GameCard*>* todos;
    size_t indice;
    bool comFoco = false;
    int status = 0;
    brls::Box *sobreposicao = nullptr, *botaoInstalar = nullptr;
    brls::Box* anel = nullptr;
    brls::Label *pct = nullptr, *rotuloBaixando = nullptr;
    void atualizarBotao();
};
