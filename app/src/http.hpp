#pragma once
#include <functional>
#include <string>
#include <vector>

struct PedidoHttp
{
    std::string url;
    std::string metodo = "GET";
    std::string corpo;                       // para POST
    std::vector<std::string> cabecalhos;     // "Nome: valor"
    std::string arquivoDestino;              // se preenchido, grava a resposta neste arquivo (em vez de guardar na memória)
    std::function<bool(double total, double feito)> progresso; // retorne false para cancelar
    long timeoutSeg = 30;
    long long retomarDe = 0;                 // continua o download de arquivo a partir deste byte (Range)
    bool arquivoGrande = false;              // Switch: cria o arquivo como "arquivo grande" (o sistema divide em partes de 4 GB sozinho no cartão FAT32)
    bool descartar = false;                  // lê e descarta a resposta (medir só a rede)
};

struct RespostaHttp
{
    long status = 0;        // código HTTP (0 = falha de rede/TLS)
    std::string corpo;
    std::string erro;       // mensagem do curl quando status == 0
    double ms = 0;
    double bytes = 0;
};

// Chamar fora da thread de interface (brls::async). HTTPS validado com o cacert.pem do app.
RespostaHttp http(const PedidoHttp& pedido);
RespostaHttp httpGet(const std::string& url, long timeoutSeg = 20);
