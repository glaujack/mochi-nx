#pragma once
#include <string>
#include <vector>

struct ArquivoJogo
{
    std::string caminho;   // relativo à pasta do servidor
    long long tamanho = 0;
    std::string tipo;      // base | update | dlc
    int versao = -1;
    std::string formato;
};

struct Semelhante
{
    std::string nome, capaUrl, capaLocal;
};

struct JogoRemoto
{
    std::string id, titulo, nome, capaUrl, bannerUrl;
    std::string capaLocal, bannerLocal;   // preenchidos depois do download
    std::string ano, nota, sinopse;       // nota já com vírgula (ex.: "9,5")
    std::vector<std::string> generos;
    double popularidade = 0;
    long long lancamento = 0;
    std::vector<Semelhante> similares;
    bool base = false;
    long long tamanhoTotal = 0;
    std::vector<ArquivoJogo> arquivos;
};

struct ResultadoBiblioteca
{
    bool ok = false;
    std::string erro;
    int pendentes = 0;                    // capas ainda sendo buscadas pelo servidor
    std::vector<JogoRemoto> jogos;
    double msIndice = 0;
};

// Chamar fora da thread de interface. Baixa /library.json e as imagens para o cache local.
ResultadoBiblioteca carregarBibliotecaComputador(const std::string& servidor, const std::string& token);
// URL de download de um arquivo do servidor (com token, se houver)
std::string urlArquivo(const std::string& servidor, const std::string& token, const std::string& caminho);
