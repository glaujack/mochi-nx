#include "fila.hpp"
#include "http.hpp"
#include <algorithm>
#include <atomic>
#include <borealis.hpp>
#include <cerrno>
#include <chrono>
#include <ctime>
#include <mutex>
#include <thread>
#include <sys/stat.h>
#include <unistd.h>

// Fila de downloads dentro do app: um download por vez, em segundo plano (brls::async), com retomada por .part.
// Se o app fechar, o download para; ao enfileirar de novo, continua de onde parou.
struct Interno
{
    ItemFila pub;
    std::string url, dest;
};

static std::mutex trava;

// Registro de downloads em sdmc:/config/mochi/downloads.log (para diagnosticar; cresce devagar, é cortado em ~200 KB)
static void logar(const std::string& msg)
{
#ifdef __SWITCH__
    const char* arq = "sdmc:/config/mochi/downloads.log";
#else
    const char* arq = "./downloads.log";
#endif
    struct stat st;
    if (stat(arq, &st) == 0 && st.st_size > 200000) remove(arq);
    if (FILE* f = fopen(arq, "a"))
    {
        time_t t = time(nullptr);
        char hora[32];
        strftime(hora, sizeof hora, "%d/%m %H:%M:%S", localtime(&t));
        fprintf(f, "%s %s\n", hora, msg.c_str());
        fclose(f);
    }
}
static std::vector<Interno> itens;
static bool rodando = false;
static std::atomic<bool> g_parar { false };   // o app está fechando: interrompe o download e não inicia outro

std::string novoIdFila()
{
    static std::atomic<int> n { 0 };
    return "t" + std::to_string((long long)time(nullptr)) + "-" + std::to_string(n++);
}

static long long tamanhoArq(const std::string& p)
{
    struct stat st;
    return stat(p.c_str(), &st) == 0 ? (long long)st.st_size : 0;
}

static void mkdirs(const std::string& caminho)
{
    for (size_t p = 1; (p = caminho.find('/', p)) != std::string::npos; p++)
    {
        std::string d = caminho.substr(0, p);
        if (d.back() == ':') continue; // "sdmc:"
        mkdir(d.c_str(), 0777);
    }
}

static void baixarUm(const std::string& id)
{
    std::string url, dest;
    long long offset = 0;
    {
        std::lock_guard<std::mutex> g(trava);
        for (auto& i : itens)
            if (i.pub.id == id) { url = i.url; dest = i.dest; i.pub.estado = "baixando"; i.pub.erro = ""; }
    }
    if (url.empty()) return;
    mkdirs(dest);
    std::string part = dest + ".part";
    offset = tamanhoArq(part);
    logar("inicio " + dest + " retomar_de=" + std::to_string(offset));
    auto t0 = std::chrono::steady_clock::now();
    double ultimoT = 0;
    long long ultimoB = offset;

    for (int tentativa = 0; tentativa < 2; tentativa++)
    {
        PedidoHttp p;
        p.url = url;
        p.arquivoDestino = part;
        p.retomarDe = offset;
        p.arquivoGrande = true;
        p.progresso = [&](double total, double feito) {
            double seg = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
            std::lock_guard<std::mutex> g(trava);
            for (auto& i : itens)
            {
                if (i.pub.id != id) continue;
                if (g_parar || i.pub.estado != "baixando") return false; // pausado, cancelado ou app fechando
                if (total > 0) i.pub.tamanho = (long long)total + offset;
                i.pub.baixado = (long long)feito + offset;
                if (seg - ultimoT >= 1.0)
                {
                    i.pub.vel = (i.pub.baixado - ultimoB) / (seg - ultimoT);
                    ultimoT = seg;
                    ultimoB = i.pub.baixado;
                }
                return true;
            }
            return false; // removido
        };
        auto r = http(p);
        logar("fim-http status=" + std::to_string(r.status) + " erro='" + r.erro + "' part=" + std::to_string(tamanhoArq(part)) + " bytes=" + std::to_string((long long)r.bytes));
        std::lock_guard<std::mutex> g(trava);
        Interno* it = nullptr;
        for (auto& i : itens) if (i.pub.id == id) it = &i;
        if (!it) { logar("cancelado: apagou .part " + part); remove(part.c_str()); return; }               // cancelado
        it->pub.vel = 0;
        if (it->pub.estado != "baixando") return;                 // pausado: mantém o .part
        if ((r.status == 200 || r.status == 206) && r.erro.empty())
        {
            remove(dest.c_str());
            int rr = rename(part.c_str(), dest.c_str());
            logar(std::string("rename ") + (rr == 0 ? "ok " : "FALHOU errno=" + std::to_string(errno) + " ") + dest + " tamanho=" + std::to_string(tamanhoArq(dest)));
            if (rr == 0) { it->pub.estado = "pronto"; it->pub.baixado = it->pub.tamanho = tamanhoArq(dest); }
            else { it->pub.estado = "erro"; it->pub.erro = "não conseguiu renomear o arquivo"; }
            return;
        }
        if (offset > 0 && (r.status == 416 || r.erro.find("range") != std::string::npos || r.erro.find("Range") != std::string::npos))
        {
            remove(part.c_str()); // servidor não aceitou retomar: recomeça do zero
            offset = 0; ultimoB = 0;
            continue;
        }
        bool falhaGravar0 = r.erro.find("writing") != std::string::npos || r.erro.find("Write") != std::string::npos;
        if (offset > 0 && falhaGravar0)
        {
            logar("falha de gravacao com retomada: recomeca do zero " + part);
            remove(part.c_str());   // .part antigo é arquivo comum (limite de 4 GB): recomeça como arquivo grande
            offset = 0; ultimoB = 0;
            continue;
        }
        it->pub.estado = "erro";
        bool falhaGravar = r.erro.find("writing") != std::string::npos || r.erro.find("Write") != std::string::npos;
        it->pub.erro = r.status == 401 ? "token recusado"
                     : r.status ? "servidor respondeu HTTP " + std::to_string(r.status)
                     : falhaGravar ? "não deu para gravar no cartão SD (cheio, ou arquivo maior que 4 GB em cartão FAT32)"
                     : "sem conexão (" + r.erro + ")";
        return;
    }
}

// Mantém a tela acesa (sem escurecer nem dormir) enquanto houver download em andamento
static void manterTelaAcesa(bool ligar)
{
    brls::sync([ligar]() {
        if (auto* pl = brls::Application::getPlatform())
            pl->disableScreenDimming(ligar, "download em andamento", "mochi");
    });
}

static void iniciarTrabalhador()
{
    if (rodando) return; // chamado com a trava
    rodando = true;
    manterTelaAcesa(true);
    brls::async([]() {
        for (;;)
        {
            std::string id;
            {
                std::lock_guard<std::mutex> g(trava);
                for (auto& i : itens) if (i.pub.estado == "esperando") { id = i.pub.id; break; }
                if (g_parar || id.empty())
                {
                    rodando = false;
                    if (!g_parar) manterTelaAcesa(false);   // terminou tudo: volta ao comportamento normal de economia
                    return;
                }
            }
            baixarUm(id);
        }
    });
}

void filaEnfileirar(const std::string& id, const std::string& nome, const std::string& url, const std::string& dest, long long tamanho,
                    const std::string& grupo, const std::string& nomeJogo, const std::string& capa)
{
    std::lock_guard<std::mutex> g(trava);
    for (auto& i : itens) if (i.pub.id == id || i.dest == dest) return; // já está na fila
    Interno n;
    n.pub.id = id; n.pub.nome = nome; n.pub.estado = "esperando"; n.pub.tamanho = tamanho;
    n.pub.baixado = tamanhoArq(dest + ".part");
    n.pub.grupo = grupo; n.pub.nomeJogo = nomeJogo; n.pub.capa = capa; n.pub.dest = dest;
    n.url = url; n.dest = dest;
    itens.push_back(n);
    iniciarTrabalhador();
}

// Registra como "pronto" um arquivo que já está completo no cartão (usado ao abrir o app)
void filaAdicionarPronto(const std::string& nome, const std::string& dest, long long tamanho,
                         const std::string& grupo, const std::string& nomeJogo, const std::string& capa)
{
    std::lock_guard<std::mutex> g(trava);
    for (auto& i : itens) if (i.dest == dest) return;
    Interno n;
    n.pub.id = novoIdFila(); n.pub.nome = nome; n.pub.estado = "pronto"; n.pub.tamanho = tamanho; n.pub.baixado = tamanho;
    n.pub.grupo = grupo; n.pub.nomeJogo = nomeJogo; n.pub.capa = capa; n.pub.dest = dest;
    n.dest = dest;
    itens.push_back(n);
}

// Move um arquivo já baixado para o novo caminho (cria as pastas); não faz nada se o novo já existir
void filaMigrar(const std::string& antigo, const std::string& novo)
{
    if (antigo == novo || tamanhoArq(antigo) == 0 || tamanhoArq(novo) != 0) return;
    mkdirs(novo);
    rename(antigo.c_str(), novo.c_str());
}

bool filaArquivoCompleto(const std::string& dest, long long tamanho)
{
    return tamanho > 0 && tamanhoArq(dest) == tamanho;
}

// Registra um download parcial deixado no cartão (.part) como "pausado", para o usuário poder retomar
void filaAdicionarPausado(const std::string& nome, const std::string& url, const std::string& dest, long long tamanho,
                          const std::string& grupo, const std::string& nomeJogo, const std::string& capa)
{
    std::lock_guard<std::mutex> g(trava);
    for (auto& i : itens) if (i.dest == dest) return;
    Interno n;
    n.pub.id = novoIdFila(); n.pub.nome = nome; n.pub.estado = "pausado"; n.pub.tamanho = tamanho;
    n.pub.baixado = tamanhoArq(dest + ".part");
    n.pub.grupo = grupo; n.pub.nomeJogo = nomeJogo; n.pub.capa = capa; n.pub.dest = dest;
    n.url = url; n.dest = dest;
    itens.push_back(n);
}

bool filaTemParcial(const std::string& dest)
{
    return tamanhoArq(dest + ".part") > 0;
}

// Ao fechar o app: interrompe o download em andamento (mantém o .part) e espera a thread terminar.
void filaParar()
{
    g_parar = true;
    for (int k = 0; k < 100; k++)   // até ~5 s
    {
        {
            std::lock_guard<std::mutex> g(trava);
            if (!rodando) return;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
}

void filaComando(const std::string& cmd, const std::string& id)
{
    std::lock_guard<std::mutex> g(trava);
    if (cmd == "clear")
    {
        itens.erase(std::remove_if(itens.begin(), itens.end(), [](const Interno& i) { return i.pub.estado == "pronto"; }), itens.end());
        return;
    }
    for (size_t k = 0; k < itens.size(); k++)
    {
        auto& i = itens[k];
        if (i.pub.id != id) continue;
        if (cmd == "pause" && (i.pub.estado == "esperando" || i.pub.estado == "baixando")) i.pub.estado = "pausado";
        else if (cmd == "resume" && (i.pub.estado == "pausado" || i.pub.estado == "erro")) { i.pub.estado = "esperando"; i.pub.erro = ""; iniciarTrabalhador(); }
        else if (cmd == "remove")
        {
            if (i.pub.estado == "pronto") itens.erase(itens.begin() + k);   // só tira da lista; o arquivo continua no SD
        }
        else if (cmd == "cancel")
        {
            bool ativo = i.pub.estado == "baixando";
            if (!ativo) remove((i.dest + ".part").c_str());
            itens.erase(itens.begin() + k); // se estava baixando, o progresso vê que sumiu e apaga o .part
        }
        return;
    }
}

std::vector<ItemFila> filaLer()
{
    std::lock_guard<std::mutex> g(trava);
    // De 2 em 2 s confere se os arquivos "prontos" ainda existem no cartão (o usuário pode ter apagado por FTP/MTP/outro app)
    static auto ultima = std::chrono::steady_clock::time_point();
    auto agora = std::chrono::steady_clock::now();
    if (agora - ultima >= std::chrono::seconds(2))
    {
        ultima = agora;
        for (size_t k = 0; k < itens.size();)
        {
            auto& i = itens[k];
            if (i.pub.estado == "pronto" && !i.dest.empty() && tamanhoArq(i.dest) != i.pub.tamanho)
            {
                std::string pasta = i.dest.substr(0, i.dest.rfind('/'));
                logar("sumiu do cartao (pronto -> removido da fila): " + i.dest + " esperado=" + std::to_string(i.pub.tamanho) + " atual=" + std::to_string(tamanhoArq(i.dest)));
                itens.erase(itens.begin() + k);
                rmdir(pasta.c_str());   // tira a pasta do jogo se ficou vazia (falha sozinho se ainda tiver arquivos)
            }
            else k++;
        }
    }
    std::vector<ItemFila> v;
    for (auto& i : itens) v.push_back(i.pub);
    return v;
}

#ifndef __SWITCH__
void filaDemo(const char* ia, const char* ib, const char* ic)
{
    std::lock_guard<std::mutex> g(trava);
    auto add = [](const char* id, const char* nome, const char* est, long long tam, long long bx, double vel, const char* capa) {
        Interno n;
        n.pub.id = id; n.pub.grupo = id; n.pub.nome = nome; n.pub.nomeJogo = nome; n.pub.estado = est;
        n.pub.tamanho = tam; n.pub.baixado = bx; n.pub.vel = vel;
        n.pub.capa = std::string(BRLS_RESOURCES) + "img/games/" + capa;
        itens.push_back(n);
    };
    add(ia, "Stardew Valley", "pronto", 935500000, 935500000, 0, "g1-capa.jpg");
    add(ib, "The Legend of Zelda - Breath of the Wild", "baixando", 10660000000LL, 4480000000LL, 12400000, "g0-capa.jpg");
    add(ic, "The Legend of Heroes - Trails Beyond the Horizon", "esperando", 8200000000LL, 0, 0, "g6-capa.jpg");
}
#endif
