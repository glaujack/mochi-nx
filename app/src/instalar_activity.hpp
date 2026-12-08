#pragma once
#include <borealis.hpp>
#include <functional>
#include <string>

// Modal "Instalar <jogo>?" (como no protótipo): escolhe Cartão SD ou Memória interna.
// destino: 0 = Cartão SD, 1 = Memória interna.
class InstalarActivity : public brls::Activity
{
  public:
    InstalarActivity(std::string nome, std::string capa, long long tamanho, int arquivos, std::function<void(int destino)> aoConfirmar);
    brls::View* createContentView() override;
    void onContentAvailable() override;

  private:
    brls::View* primeiroFoco = nullptr;
    std::string nome, capa;
    long long tamanho;
    int arquivos;
    std::function<void(int)> aoConfirmar;
};

// Abre o modal para o jogo (grupo) cujos arquivos já estão todos baixados.
void abrirModalInstalar(const std::string& grupo);
