#pragma once
#include <string>

// Favoritos do usuário (ids de jogo), guardados em sdmc:/config/mochi/favoritos.txt
bool ehFavorito(const std::string& id);
void alternarFavorito(const std::string& id);
