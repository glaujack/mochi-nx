#pragma once
#include <string>
#include <vector>

// Cliente da fila do Mochi Service: comandos por arquivos em inbox/, estado lido de queue.json.
struct ItemFila
{
    std::string id, nome, estado, erro;
    std::string grupo, nomeJogo, capa, dest;   // jogo a que o arquivo pertence, capa local e caminho final   // estado: esperando | baixando | pausado | pronto | erro
    long long tamanho = 0, baixado = 0;
    double vel = 0;
};

std::string novoIdFila();
void filaEnfileirar(const std::string& id, const std::string& nome, const std::string& url, const std::string& dest, long long tamanho,
                    const std::string& grupo = "", const std::string& nomeJogo = "", const std::string& capa = "");
void filaAdicionarPronto(const std::string& nome, const std::string& dest, long long tamanho,
                         const std::string& grupo, const std::string& nomeJogo, const std::string& capa);
void filaMigrar(const std::string& antigo, const std::string& novo);
bool filaArquivoCompleto(const std::string& dest, long long tamanho);   // existe no cartão com o tamanho esperado
void filaAdicionarPausado(const std::string& nome, const std::string& url, const std::string& dest, long long tamanho,
                          const std::string& grupo, const std::string& nomeJogo, const std::string& capa);
bool filaTemParcial(const std::string& dest);   // existe um .part (download interrompido)
void filaParar();                               // chamar ao fechar o app
void filaComando(const std::string& cmd, const std::string& id);   // pause | resume | cancel | clear
std::vector<ItemFila> filaLer();

#ifndef __SWITCH__
void filaDemo(const char* ia = "a", const char* ib = "b", const char* ic = "c"); // só para capturas de tela no Mac
#endif
