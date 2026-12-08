#pragma once
#include "config.hpp"
#include <borealis.hpp>
#include <string>

// Atualização automática: ao abrir, o app pergunta ao Mochi Server se há um mochi.nro diferente do instalado.
// Baixa, confere o SHA-256, troca /switch/mochi.nro (guardando mochi.nro.bak) e reabre o app.
struct InfoAtualizacao
{
    std::string sha256;
    long long tamanho = 0;
};

// Chamar em brls::async: devolve true se o servidor oferece uma versão diferente da instalada.
bool existeAtualizacao(const Config& cfg, InfoAtualizacao& info);

// Etapa 2 da atualização: chamar no início do main. Retorna true se o app só veio trocar o mochi.nro (então deve sair).
bool aplicarAtualizacaoPendente(int argc, char** argv);
void limparRestosAtualizacao();

// Modal "Nova versão do Mochi": A atualiza, B deixa para depois.
class AtualizarActivity : public brls::Activity
{
  public:
    AtualizarActivity(Config cfg, InfoAtualizacao info) : cfg(std::move(cfg)), info(std::move(info)) {}
    brls::View* createContentView() override;
    void onContentAvailable() override;

  private:
    Config cfg;
    InfoAtualizacao info;
    brls::View* foco = nullptr;
};
