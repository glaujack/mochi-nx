#pragma once
#include "fonte_computador.hpp"
#include <borealis.hpp>
#include <functional>

// Modal de detalhe do jogo (A no card da Home), como no protótipo.
// status: 0 = não baixado, 1 = na fila / baixando, 2 = pronto para instalar
class DetalheActivity : public brls::Activity
{
  public:
    DetalheActivity(JogoRemoto jogo, int status, std::function<void()> aoBaixar, std::function<void()> aoInstalar);
    brls::View* createContentView() override;
    void onContentAvailable() override;

  private:
    JogoRemoto jogo;
    int status;
    std::function<void()> aoBaixar, aoInstalar;
    brls::View* primeiroFoco = nullptr;
};
