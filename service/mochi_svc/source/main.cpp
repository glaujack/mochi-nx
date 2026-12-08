// Mochi Service: sysmodule que baixa a fila de downloads em segundo plano.
//  - Fila persistente: sdmc:/config/mochi/queue.json (o serviço é o único que escreve)
//  - Comandos do app: arquivos .json em sdmc:/config/mochi/inbox/ (add, pause, resume, cancel, clear)
//  - Download HTTP com retomada (Range) em arquivo .part; ao terminar, renomeia para o destino
//  - Log: sdmc:/config/mochi/service.log
#define _GNU_SOURCE 1
#include <arpa/inet.h>
#include <dirent.h>
#include <errno.h>
#include <netdb.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>
#include <string>
#include <vector>
#include <switch.h>
#include "json.hpp"

#define INNER_HEAP_SIZE 0x600000
#define DIR_MOCHI "sdmc:/config/mochi"
#define DIR_INBOX "sdmc:/config/mochi/inbox"
#define ARQ_FILA "sdmc:/config/mochi/queue.json"

extern "C" {
u32 __nx_applet_type = AppletType_None;
u32 __nx_fs_num_sessions = 1;

void __libnx_initheap(void)
{
    static u8 inner_heap[INNER_HEAP_SIZE];
    extern void* fake_heap_start;
    extern void* fake_heap_end;
    fake_heap_start = inner_heap;
    fake_heap_end   = inner_heap + sizeof(inner_heap);
}

void __appInit(void)
{
    Result rc = smInitialize();
    if (R_FAILED(rc)) diagAbortWithResult(MAKERESULT(Module_Libnx, LibnxError_InitFail_SM));
    rc = setsysInitialize();
    if (R_SUCCEEDED(rc))
    {
        SetSysFirmwareVersion fw;
        if (R_SUCCEEDED(setsysGetFirmwareVersion(&fw))) hosversionSet(MAKEHOSVERSION(fw.major, fw.minor, fw.micro));
        setsysExit();
    }
    rc = fsInitialize();
    if (R_FAILED(rc)) diagAbortWithResult(MAKERESULT(Module_Libnx, LibnxError_InitFail_FS));
    fsdevMountSdmc();
    nifmInitialize(NifmServiceType_User);
    SocketInitConfig cfg = *(socketGetDefaultInitConfig());
    cfg.num_bsd_sessions    = 2;
    cfg.sb_efficiency       = 2;
    cfg.tcp_rx_buf_size     = 0x40000;
    cfg.tcp_rx_buf_max_size = 0x80000;
    cfg.tcp_tx_buf_size     = 0x8000;
    cfg.tcp_tx_buf_max_size = 0x20000;
    socketInitialize(&cfg);
    smExit();
}

void __appExit(void)
{
    socketExit();
    nifmExit();
    fsdevUnmountAll();
    fsExit();
}
}

using json = nlohmann::json;

static void logar(const char* fmt, ...)
{
    FILE* f = fopen(DIR_MOCHI "/service.log", "a");
    if (!f) return;
    char buf[300];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    fprintf(f, "[%llu s] %s\n", (unsigned long long)(armGetSystemTick() / armGetSystemTickFreq()), buf);
    fclose(f);
}

struct Item
{
    std::string id, nome, url, dest, estado = "esperando", erro;
    long long tamanho = 0, baixado = 0;
    double vel = 0;
    int tentativas = 0;
};

static std::vector<Item> fila;
static bool sujo = false;

static Item* achar(const std::string& id)
{
    for (auto& i : fila) if (i.id == id) return &i;
    return nullptr;
}

static std::string str(const json& o, const char* k)
{
    if (o.is_object() && o.contains(k) && o[k].is_string()) return o[k].get<std::string>();
    return "";
}
static long long num(const json& o, const char* k)
{
    if (o.is_object() && o.contains(k) && o[k].is_number()) return o[k].get<long long>();
    return 0;
}

static const char* acharCI(const char* h, const char* n)
{
    size_t m = strlen(n);
    for (; *h; h++) if (strncasecmp(h, n, m) == 0) return h;
    return nullptr;
}

static bool lerArquivo(const char* p, std::string& s)
{
    FILE* f = fopen(p, "rb");
    if (!f) return false;
    char b[4096];
    size_t n;
    s.clear();
    while ((n = fread(b, 1, sizeof b, f)) > 0) s.append(b, n);
    fclose(f);
    return true;
}

static void salvarFila()
{
    json arr = json::array();
    for (const auto& i : fila)
        arr.push_back({ { "id", i.id }, { "nome", i.nome }, { "url", i.url }, { "dest", i.dest }, { "estado", i.estado }, { "erro", i.erro },
                        { "tamanho", i.tamanho }, { "baixado", i.baixado }, { "vel", i.vel } });
    std::string s = arr.dump();
    FILE* f = fopen(ARQ_FILA ".tmp", "wb");
    if (!f) return;
    fwrite(s.data(), 1, s.size(), f);
    fclose(f);
    remove(ARQ_FILA);
    rename(ARQ_FILA ".tmp", ARQ_FILA);
    sujo = false;
}

static void carregarFila()
{
    std::string s;
    if (!lerArquivo(ARQ_FILA, s)) return;
    json j = json::parse(s, nullptr, false);
    if (j.is_discarded() || !j.is_array()) return;
    for (const auto& o : j)
    {
        Item i;
        i.id = str(o, "id"); i.nome = str(o, "nome"); i.url = str(o, "url"); i.dest = str(o, "dest");
        i.estado = str(o, "estado"); i.erro = str(o, "erro");
        i.tamanho = num(o, "tamanho"); i.baixado = num(o, "baixado");
        if (i.estado == "baixando") i.estado = "esperando";
        if (!i.id.empty()) fila.push_back(i);
    }
}

static void mkdirs(const std::string& caminho) // cria as pastas de um caminho de arquivo (após "sdmc:/")
{
    for (size_t p = 6; (p = caminho.find('/', p)) != std::string::npos; p++)
        mkdir(caminho.substr(0, p).c_str(), 0777);
}

static long long tamanhoArquivo(const std::string& p)
{
    struct stat st;
    return stat(p.c_str(), &st) == 0 ? (long long)st.st_size : 0;
}

// Lê e executa os comandos do app. Retorna true se algo mudou.
static bool processarInbox()
{
    DIR* d = opendir(DIR_INBOX);
    if (!d) return false;
    std::vector<std::string> arqs;
    while (struct dirent* e = readdir(d))
    {
        std::string n = e->d_name;
        if (n.size() > 5 && n.substr(n.size() - 5) == ".json") arqs.push_back(n);
    }
    closedir(d);
    bool mudou = false;
    for (const auto& n : arqs)
    {
        std::string caminho = std::string(DIR_INBOX) + "/" + n, s;
        if (lerArquivo(caminho.c_str(), s))
        {
            json j = json::parse(s, nullptr, false);
            std::string cmd = str(j, "cmd"), id = str(j, "id");
            if (cmd == "add" && !id.empty() && !achar(id))
            {
                Item i;
                i.id = id; i.nome = str(j, "nome"); i.url = str(j, "url"); i.dest = str(j, "dest"); i.tamanho = num(j, "tamanho");
                fila.push_back(i);
                logar("adicionado: %s", i.nome.c_str());
                mudou = true;
            }
            else if (Item* i = achar(id))
            {
                if (cmd == "pause" && (i->estado == "esperando" || i->estado == "baixando")) { i->estado = "pausado"; mudou = true; }
                else if (cmd == "resume" && (i->estado == "pausado" || i->estado == "erro")) { i->estado = "esperando"; i->erro = ""; i->tentativas = 0; mudou = true; }
                else if (cmd == "cancel")
                {
                    remove((i->dest + ".part").c_str());
                    for (size_t k = 0; k < fila.size(); k++) if (fila[k].id == id) { fila.erase(fila.begin() + k); break; }
                    logar("cancelado %s", id.c_str());
                    mudou = true;
                }
            }
            else if (cmd == "clear")
            {
                for (size_t k = 0; k < fila.size();) { if (fila[k].estado == "pronto") fila.erase(fila.begin() + k); else k++; }
                mudou = true;
            }
        }
        remove(caminho.c_str());
    }
    if (mudou) sujo = true;
    return mudou;
}

static bool redeOk()
{
    NifmInternetConnectionType t;
    u32 forca;
    NifmInternetConnectionStatus st;
    return R_SUCCEEDED(nifmGetInternetConnectionStatus(&t, &forca, &st)) && st == NifmInternetConnectionStatus_Connected;
}

static void falha(const std::string& id, const std::string& msg, bool definitivo)
{
    Item* i = achar(id);
    if (!i || i->estado != "baixando") return;
    i->vel = 0;
    i->tentativas++;
    i->erro = msg;
    i->estado = (definitivo || i->tentativas >= 5) ? "erro" : "esperando";
    logar("%s: %s (tentativa %d)", i->nome.c_str(), msg.c_str(), i->tentativas);
    sujo = true;
    salvarFila();
    if (i->estado == "esperando")
        for (int k = 0; k < 10; k++) { svcSleepThread(1000000000ULL); processarInbox(); }
}

static void baixarItem(const std::string& id)
{
    Item* it = achar(id);
    if (!it) return;
    it->estado = "baixando";
    it->erro = "";
    sujo = true;
    salvarFila();
    std::string url = it->url, dest = it->dest, nome = it->nome;
    char host[128] = { 0 }, caminho[1000] = "/";
    int porta = 80;
    if (url.compare(0, 7, "http://") != 0) { falha(id, "somente http por enquanto", true); return; }
    if (sscanf(url.c_str(), "http://%127[^:/]:%d%999s", host, &porta, caminho) < 2)
    {
        porta = 80;
        if (sscanf(url.c_str(), "http://%127[^/]%999s", host, caminho) < 1) { falha(id, "URL inválida", true); return; }
    }
    mkdirs(dest);
    std::string part = dest + ".part";
    long long offset = tamanhoArquivo(part);

    int s = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in a;
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_port = htons(porta);
    a.sin_addr.s_addr = inet_addr(host);
    if (a.sin_addr.s_addr == INADDR_NONE)
    {
        struct hostent* he = gethostbyname(host);
        if (!he) { if (s >= 0) close(s); falha(id, "DNS falhou", false); return; }
        memcpy(&a.sin_addr, he->h_addr_list[0], 4);
    }
    struct timeval tv = { 5, 0 };
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
    if (s < 0 || connect(s, (struct sockaddr*)&a, sizeof a) < 0) { if (s >= 0) close(s); falha(id, "sem conexão com o servidor", false); return; }

    char req[1500];
    int n = snprintf(req, sizeof req, "GET %s HTTP/1.1\r\nHost: %s\r\nConnection: close\r\n%s", caminho, host, "");
    if (offset > 0) n += snprintf(req + n, sizeof req - n, "Range: bytes=%lld-\r\n", offset);
    n += snprintf(req + n, sizeof req - n, "\r\n");
    send(s, req, n, 0);

    static char buf[0x20000];
    static char hdr[4096];
    int hlen = 0;
    bool cab = true, ok = false;
    FILE* f = nullptr;
    long long recebido = 0;
    u64 freq = armGetSystemTickFreq(), tUlt = armGetSystemTick(), tDado = tUlt;
    long long bytesUlt = 0;
    std::string motivo = "conexão encerrada";
    bool definitivo = false;
    for (;;)
    {
        int r = recv(s, buf, sizeof buf, 0);
        u64 agora = armGetSystemTick();
        if (r < 0 && (errno == EAGAIN || errno == EWOULDBLOCK))
        {
            if ((agora - tDado) / (double)freq > 25.0) { motivo = "sem dados por 25 s"; break; }
        }
        else if (r <= 0) break;
        else
        {
            tDado = agora;
            char* p = buf;
            int len = r;
            if (cab)
            {
                int cp = r;
                if (hlen + cp > (int)sizeof hdr - 1) cp = sizeof hdr - 1 - hlen;
                memcpy(hdr + hlen, buf, cp);
                hlen += cp;
                hdr[hlen] = 0;
                char* fim = strstr(hdr, "\r\n\r\n");
                if (!fim) continue;
                int off = (int)(fim + 4 - hdr) - (hlen - cp);
                int status = 0;
                sscanf(hdr, "HTTP/1.%*d %d", &status);
                if (status != 200 && status != 206) { snprintf(buf, sizeof buf, "servidor respondeu HTTP %d", status); motivo = buf; definitivo = (status == 401 || status == 404); break; }
                long long total = 0;
                if (status == 206)
                {
                    const char* cr = acharCI(hdr, "Content-Range:");
                    long long a1, b1;
                    if (cr && sscanf(cr, "Content-Range: bytes %lld-%lld/%lld", &a1, &b1, &total) < 3) total = 0;
                    f = fopen(part.c_str(), "ab");
                    recebido = offset;
                }
                else
                {
                    const char* cl = acharCI(hdr, "Content-Length:");
                    if (cl) sscanf(cl, "Content-Length: %lld", &total);
                    f = fopen(part.c_str(), "wb");
                    recebido = 0;
                }
                if (!f) { motivo = "não abriu o arquivo de destino"; definitivo = true; break; }
                setvbuf(f, nullptr, _IOFBF, 1 << 18);
                if (Item* i = achar(id)) { if (total > 0) i->tamanho = total; i->baixado = recebido; }
                bytesUlt = recebido;
                cab = false;
                p = buf + off;
                len = r - off;
                logar("baixando %s (a partir de %lld)", nome.c_str(), recebido);
            }
            if (len > 0 && f) { fwrite(p, 1, len, f); recebido += len; }
        }
        // a cada ~1 s: atualiza a fila e lê comandos do app
        double dt = (agora - tUlt) / (double)freq;
        if (dt >= 1.0)
        {
            processarInbox();
            Item* i = achar(id);
            if (!i || i->estado != "baixando") { motivo = ""; break; } // pausado ou cancelado
            i->baixado = recebido;
            i->vel = (recebido - bytesUlt) / dt;
            bytesUlt = recebido;
            tUlt = agora;
            salvarFila();
        }
        Item* i2 = achar(id);
        if (i2 && i2->tamanho > 0 && recebido >= i2->tamanho) { ok = true; break; }
    }
    if (f) fclose(f);
    close(s);
    Item* i = achar(id);
    if (!i) return; // cancelado
    if (ok)
    {
        remove(dest.c_str());
        if (rename(part.c_str(), dest.c_str()) != 0) { falha(id, "não conseguiu renomear o arquivo", true); return; }
        i->baixado = i->tamanho;
        i->vel = 0;
        i->estado = "pronto";
        logar("PRONTO: %s (%lld bytes)", nome.c_str(), i->tamanho);
        salvarFila();
    }
    else if (i->estado == "baixando")
        falha(id, motivo, definitivo);
    else
    {
        i->baixado = recebido; i->vel = 0; // pausado
        salvarFila();
    }
}

int main(int argc, char* argv[])
{
    mkdir("sdmc:/config", 0777);
    mkdir(DIR_MOCHI, 0777);
    mkdir(DIR_INBOX, 0777);
    if (tamanhoArquivo(DIR_MOCHI "/service.log") > 200000) remove(DIR_MOCHI "/service.log");
    logar("Mochi Service iniciou");
    carregarFila();
    salvarFila();
    u64 ultimoVivo = armGetSystemTick();
    for (;;)
    {
        processarInbox();
        if (sujo) salvarFila();
        Item* prox = nullptr;
        for (auto& i : fila) if (i.estado == "esperando") { prox = &i; break; }
        if (prox && redeOk())
        {
            std::string id = prox->id;
            baixarItem(id);
        }
        else
            svcSleepThread(1000000000ULL);
        if ((armGetSystemTick() - ultimoVivo) / (double)armGetSystemTickFreq() > 600)
        {
            ultimoVivo = armGetSystemTick();
            logar("vivo (%d na fila)", (int)fila.size());
        }
    }
    return 0;
}
