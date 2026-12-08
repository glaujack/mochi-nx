#pragma once
#include <string>

// Configuração do usuário, em sdmc:/config/mochi/config.json (Switch) ou ./mochi-config.json (Mac).
// Ex.: {"servidor":"http://192.168.0.10:8080","token":"","igdb_id":"...","igdb_secret":"..."}
struct Config
{
    std::string servidor;   // endereço do Mochi Server (fonte Computador)
    std::string token;      // token do servidor (opcional)
    std::string igdbId;     // credenciais Twitch/IGDB do próprio usuário
    std::string igdbSecret;
};

std::string pastaDados();           // pasta de configuração/cache (termina sem barra)
std::string pastaDownloads();       // onde os jogos baixados ficam
Config carregarConfig();

// Grava servidor e token em config.json, preservando os demais campos. Devolve false se não conseguir gravar.
bool salvarConfig(const Config& c);
