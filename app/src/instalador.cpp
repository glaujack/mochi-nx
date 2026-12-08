#include "instalador.hpp"
#include <borealis.hpp>

// TODO (próxima etapa): ler o PFS0 do .nsp, gravar os NCAs via ncm, registrar com ns/es e importar tickets.
void iniciarInstalacao(const std::vector<std::string>& caminhos, int destino)
{
    brls::Logger::info("[instalador] pedido: {} arquivo(s) para {}", caminhos.size(), destino == 0 ? "Cartão SD" : "Memória interna");
    brls::Application::notify("Instalador ainda em construção (" + std::string(destino == 0 ? "Cartão SD" : "Memória interna") + ")");
}
