#pragma once
#include <borealis.hpp>
#include <string>

class HomeActivity : public brls::Activity
{
  public:
    brls::View* createContentView() override;
};

// Abre o detalhe do jogo (usado pela tela de Downloads). Retorna false se o jogo não estiver na biblioteca carregada.
bool abrirDetalheDoJogo(const std::string& id);
