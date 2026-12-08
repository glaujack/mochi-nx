#include "versao.hpp"
#include "http.hpp"
#include <borealis.hpp>
#include <chrono>
#include <cstdio>
#include <curl/curl.h>
#include <mutex>
#include <unistd.h>
#ifdef __SWITCH__
#include <switch.h>
#endif

struct Destino
{
    std::string* memoria = nullptr;
    FILE* arquivo = nullptr;
    bool descartar = false;
    double bytes = 0;
};

static size_t acumular(char* dados, size_t tam, size_t n, void* p)
{
    auto* d = static_cast<Destino*>(p);
    d->bytes += tam * n;
    if (d->descartar) return tam * n;
    if (d->arquivo) return fwrite(dados, tam, n, d->arquivo) * tam;
    d->memoria->append(dados, tam * n);
    return tam * n;
}

struct Prog
{
    const PedidoHttp* pedido;
};

static int progressoCb(void* p, curl_off_t total, curl_off_t feito, curl_off_t, curl_off_t)
{
    auto* pr = static_cast<Prog*>(p);
    if (pr->pedido->progresso && !pr->pedido->progresso((double)total, (double)feito)) return 1; // cancela
    return 0;
}

RespostaHttp http(const PedidoHttp& pedido)
{
    static std::once_flag uma;
    std::call_once(uma, [] { curl_global_init(CURL_GLOBAL_DEFAULT); });

    RespostaHttp r;
    CURL* c = curl_easy_init();
    if (!c)
    {
        r.erro = "curl_easy_init falhou";
        return r;
    }
    Destino dest;
    dest.memoria = &r.corpo;
    dest.descartar = pedido.descartar;
    if (!pedido.arquivoDestino.empty())
    {
#ifdef __SWITCH__
        if (pedido.arquivoGrande && pedido.retomarDe == 0)
        {
            // Cartão FAT32: um arquivo comum para em 4 GB. Pedindo um "arquivo grande" (mesmo método do MTP/FTP do sphaira)
            // o sistema guarda em partes de 4 GB e o app continua vendo um arquivo só.
            unlink(pedido.arquivoDestino.c_str());
            FsFileSystem* fs = fsdevGetDeviceFileSystem("sdmc");
            const std::string& p = pedido.arquivoDestino;
            size_t dp = p.find(':');
            if (fs && dp != std::string::npos) fsFsCreateFile(fs, p.c_str() + dp + 1, 0, FsCreateOption_BigFile);
        }
#endif
        dest.arquivo = fopen(pedido.arquivoDestino.c_str(), pedido.retomarDe > 0 ? "ab" : "wb");
        if (dest.arquivo) setvbuf(dest.arquivo, nullptr, _IOFBF, 1 << 20);
        if (!dest.arquivo)
        {
            r.erro = "não foi possível criar " + pedido.arquivoDestino;
            curl_easy_cleanup(c);
            return r;
        }
    }
    std::string ca = std::string(BRLS_RESOURCES) + "cacert.pem";
    curl_slist* cab = nullptr;
    for (const auto& h : pedido.cabecalhos) cab = curl_slist_append(cab, h.c_str());
    Prog prog { &pedido };

    curl_easy_setopt(c, CURLOPT_URL, pedido.url.c_str());
    curl_easy_setopt(c, CURLOPT_CAINFO, ca.c_str());
    curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 10L);
    if (pedido.arquivoDestino.empty())
        curl_easy_setopt(c, CURLOPT_TIMEOUT, pedido.timeoutSeg);
    else
    {
        curl_easy_setopt(c, CURLOPT_LOW_SPEED_LIMIT, 1024L); // download longo: só aborta se travar
        curl_easy_setopt(c, CURLOPT_LOW_SPEED_TIME, 30L);
    }
    curl_easy_setopt(c, CURLOPT_BUFFERSIZE, 262144L);
    if (pedido.retomarDe > 0) curl_easy_setopt(c, CURLOPT_RESUME_FROM_LARGE, (curl_off_t)pedido.retomarDe);
    curl_easy_setopt(c, CURLOPT_USERAGENT, "Mochi/" MOCHI_VERSAO);
    if (cab) curl_easy_setopt(c, CURLOPT_HTTPHEADER, cab);
    if (pedido.metodo == "POST")
    {
        curl_easy_setopt(c, CURLOPT_POST, 1L);
        curl_easy_setopt(c, CURLOPT_POSTFIELDS, pedido.corpo.c_str());
        curl_easy_setopt(c, CURLOPT_POSTFIELDSIZE, (long)pedido.corpo.size());
    }
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, acumular);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, &dest);
    curl_easy_setopt(c, CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(c, CURLOPT_XFERINFOFUNCTION, progressoCb);
    curl_easy_setopt(c, CURLOPT_XFERINFODATA, &prog);
    char erroBuf[CURL_ERROR_SIZE] = { 0 };
    curl_easy_setopt(c, CURLOPT_ERRORBUFFER, erroBuf);

    auto t0 = std::chrono::steady_clock::now();
    CURLcode rc = curl_easy_perform(c);
    r.ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    r.bytes = dest.bytes;
    if (rc == CURLE_OK)
        curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &r.status);
    else
        r.erro = erroBuf[0] ? erroBuf : curl_easy_strerror(rc);
    if (dest.arquivo) fclose(dest.arquivo);
    if (cab) curl_slist_free_all(cab);
    curl_easy_cleanup(c);
    return r;
}

RespostaHttp httpGet(const std::string& url, long timeoutSeg)
{
    PedidoHttp p;
    p.url = url;
    p.timeoutSeg = timeoutSeg;
    return http(p);
}
