#pragma once
#include <borealis.hpp>
#include <functional>
#include <string>
#include <vector>

// Menu "Filtrar por": lista de opções com ✓ na atual.
class ListaActivity : public brls::Activity
{
  public:
    ListaActivity(std::string titulo, std::vector<std::string> opcoes, int atual, std::function<void(int)> aoEscolher);
    brls::View* createContentView() override;
    void onContentAvailable() override;

  private:
    std::string titulo;
    std::vector<std::string> opcoes;
    int atual;
    std::function<void(int)> aoEscolher;
    brls::View* primeiroFoco = nullptr;
};

// Modal "Gêneros": grade de 23 gêneros do IGDB, vários podem ser escolhidos.
class GenerosActivity : public brls::Activity
{
  public:
    GenerosActivity(std::vector<std::string> selecionados, std::function<void(std::vector<std::string>)> aoAplicar);
    brls::View* createContentView() override;
    void onContentAvailable() override;

  private:
    std::vector<std::string> sel;
    std::function<void(std::vector<std::string>)> aoAplicar;
    brls::View* primeiroFoco = nullptr;
};

extern const std::vector<std::string> GENEROS_IGDB;
