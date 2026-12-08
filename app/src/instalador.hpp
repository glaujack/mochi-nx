#pragma once
#include <string>
#include <vector>

// Instala os arquivos (.nsp/.nsz) já baixados. destino: 0 = Cartão SD, 1 = Memória interna.
// Roda em segundo plano; o andamento aparece na tela de Downloads.
void iniciarInstalacao(const std::vector<std::string>& caminhos, int destino);
