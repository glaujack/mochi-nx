#pragma once
#include <borealis.hpp>
#include <string>

// Helpers visuais compartilhados (fonte Inter / copo copo, dicas de botões)
class RotuloFonte : public brls::Label
{
  public:
    void usarFonte(int f) { if (f >= 0) this->font = f; }
};

int carregarFonte(const std::string& nome, const std::string& arquivo);
// peso: 400, 600 ou 700 (Inter); 0 = logo (copo copo Black Extended)
RotuloFonte* texto(const std::string& t, float tam, NVGcolor cor, int peso = 400);
brls::Box* dica(const std::string& botao, const std::string& rotulo);
brls::Image* icone(const char* nome);                       // ícone 20x20 de resources/img/icons
brls::Box* iconeComSelo(const char* nome, const std::string& n); // ícone com selo numérico
