#pragma once
#include <borealis.hpp>
#include <functional>

// Tela de Fontes (engrenagem da Home): de onde o Mochi pega a biblioteca de jogos.
// Hoje só a fonte "Computador" (Mochi Server): endereço, token e teste de conexão.
class FontesActivity : public brls::Activity
{
  public:
    explicit FontesActivity(std::function<void()> aoSair) : aoSair(std::move(aoSair)) {}
    std::function<void()> aoSair;
    brls::View* createContentView() override;
    void onContentAvailable() override;

    struct Estado;
    Estado* estado = nullptr;
};
