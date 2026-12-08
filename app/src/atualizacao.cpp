#include "atualizacao.hpp"
#include "componentes.hpp"
#include "fonte.hpp"
#include "http.hpp"
#include "json.hpp"
#include <cstdio>
#include <cstring>
#include <memory>
#include <sys/stat.h>
#include <unistd.h>
#ifdef __SWITCH__
#include <switch.h>
#endif

static const char* NRO = "sdmc:/switch/mochi.nro";

static std::string codificar(const std::string& s)
{
    static const char* h = "0123456789ABCDEF";
    std::string o;
    for (unsigned char c : s)
    {
        if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') o += c;
        else { o += '%'; o += h[c >> 4]; o += h[c & 15]; }
    }
    return o;
}

static std::string urlApp(const Config& cfg, const char* rota)
{
    return cfg.servidor + rota + (cfg.token.empty() ? "" : "?token=" + codificar(cfg.token));
}

// SHA-256 de um arquivo (hex minúsculo); vazio se não conseguir ler
static std::string sha256Arquivo(const std::string& caminho)
{
#ifdef __SWITCH__
    FILE* f = fopen(caminho.c_str(), "rb");
    if (!f) return "";
    Sha256Context ctx;
    sha256ContextCreate(&ctx);
    std::unique_ptr<unsigned char[]> buf(new unsigned char[1 << 20]);
    size_t n;
    while ((n = fread(buf.get(), 1, 1 << 20, f)) > 0) sha256ContextUpdate(&ctx, buf.get(), n);
    fclose(f);
    u8 h[SHA256_HASH_SIZE];
    sha256ContextGetHash(&ctx, h);
    char hex[SHA256_HASH_SIZE * 2 + 1];
    for (int i = 0; i < SHA256_HASH_SIZE; i++) snprintf(hex + i * 2, 3, "%02x", h[i]);
    return hex;
#else
    (void)caminho;
    return "";
#endif
}

// Pergunta ao servidor qual é a versão publicada (SHA-256 e tamanho)
static bool infoDoServidor(const Config& cfg, InfoAtualizacao& info)
{
    if (cfg.servidor.empty()) return false;
    auto r = httpGet(urlApp(cfg, "/app/version.json"), 8);
    if (r.status != 200) return false;
    auto j = nlohmann::json::parse(r.corpo, nullptr, false);
    if (j.is_discarded() || !j.contains("sha256") || !j["sha256"].is_string()) return false;
    info.sha256 = j["sha256"].get<std::string>();
    info.tamanho = j.value("tamanho", 0LL);
    return info.sha256.size() == 64 && info.tamanho > 0;
}

bool existeAtualizacao(const Config& cfg, InfoAtualizacao& info)
{
#ifdef __SWITCH__
    if (!infoDoServidor(cfg, info)) return false;
    return sha256Arquivo(NRO) != info.sha256;   // o instalado é diferente do que o servidor oferece
#else
    (void)cfg; (void)info;
    return false;
#endif
}

// Etapa 2 (o app roda como mochi.nro.new): o mochi.nro de verdade não está aberto, então dá para trocá-lo.
// Um .nro em execução fica aberto pelo sistema (romfs), por isso a troca não pode ser feita pelo próprio mochi.nro.
bool aplicarAtualizacaoPendente(int argc, char** argv)
{
#ifdef __SWITCH__
    if (argc < 2 || strcmp(argv[argc - 1], "--aplicar-atualizacao") != 0) return false;
    std::string novo = std::string(NRO) + ".new", bak = std::string(NRO) + ".bak";
    struct stat st;
    if (stat(novo.c_str(), &st) == 0)
    {
        unlink(bak.c_str());
        bool tinha = rename(NRO, bak.c_str()) == 0;
        bool ok = false;
        if (FILE* in = fopen(novo.c_str(), "rb"))
        {
            if (FILE* out = fopen(NRO, "wb"))
            {
                std::unique_ptr<char[]> buf(new char[1 << 20]);
                size_t n;
                ok = true;
                while ((n = fread(buf.get(), 1, 1 << 20, in)) > 0)
                    if (fwrite(buf.get(), 1, n, out) != n) { ok = false; break; }
                ok = (fclose(out) == 0) && ok;
            }
            fclose(in);
        }
        struct stat so;
        if (!ok || stat(NRO, &so) != 0 || so.st_size != st.st_size)
        {
            unlink(NRO);
            if (tinha) rename(bak.c_str(), NRO);   // desfaz: volta a versão anterior
        }
    }
    envSetNextLoad(NRO, NRO);   // reabre o Mochi (agora já o novo)
    return true;
#else
    (void)argc; (void)argv;
    return false;
#endif
}

// Chamado no início normal do app: apaga o resto da atualização (o .new já não está em uso)
void limparRestosAtualizacao()
{
    unlink((std::string(NRO) + ".new").c_str());
}

// Baixa e confere o novo mochi.nro (em mochi.nro.new). Retorna "" se deu certo, senão a mensagem de erro.
// A troca de verdade acontece na etapa 2 (aplicarAtualizacaoPendente), com o app rodando a partir do .new.
static std::string baixarEConferir(const Config& cfg, InfoAtualizacao info, const std::function<void(float)>& progresso)
{
    // o servidor pode ter publicado outra versão desde que o modal abriu: usa sempre a mais recente
    InfoAtualizacao atual;
    if (infoDoServidor(cfg, atual)) info = atual;
    std::string novo = std::string(NRO) + ".new";
    unlink(novo.c_str());
    PedidoHttp p;
    p.url = urlApp(cfg, "/app/mochi.nro");
    p.arquivoDestino = novo;
    p.timeoutSeg = 600;
    p.progresso = [&](double total, double feito) { if (total > 0) progresso((float)(feito / total)); return true; };
    auto r = http(p);
    if (r.status != 200) { unlink(novo.c_str()); return r.status == 0 ? "Sem conexão com o servidor." : "O servidor respondeu " + std::to_string(r.status) + "."; }
    struct stat st;
    if (stat(novo.c_str(), &st) != 0 || st.st_size != info.tamanho) { unlink(novo.c_str()); return "Download incompleto."; }
    if (sha256Arquivo(novo) != info.sha256) { unlink(novo.c_str()); return "Arquivo corrompido (SHA-256 não confere). Tente de novo."; }
    return "";
}

brls::View* AtualizarActivity::createContentView()
{
    auto* fundo = new brls::Box(brls::Axis::COLUMN);
    fundo->setBackgroundColor(nvgRGBA(255, 255, 255, 230));
    fundo->setJustifyContent(brls::JustifyContent::CENTER);
    fundo->setAlignItems(brls::AlignItems::CENTER);

    auto* modal = new brls::Box(brls::Axis::COLUMN);
    modal->setWidth(560);
    modal->setBackgroundColor(nvgRGB(255, 255, 255));
    modal->setCornerRadius(16);
    modal->setBorderThickness(2.5f);
    modal->setBorderColor(nvgRGB(195, 91, 255));
    modal->setPadding(28, 32, 26, 32);
    fundo->addView(modal);

    modal->addView(texto("Nova versão do Mochi", 20, nvgRGB(10, 12, 16), 600));
    char t[96];
    snprintf(t, sizeof t, "%.1f MB · baixa pelo seu Mochi Server e reabre o app.", info.tamanho / 1e6);
    std::string sub = t;
    for (auto& c : sub) if (c == '.') c = ',';
    auto* s = texto(sub, 14, nvgRGB(107, 111, 120), 400);
    s->setMarginTop(6);
    modal->addView(s);

    auto* botao = new CaixaFoco();
    botao->raio = 11;
    botao->setAxis(brls::Axis::ROW);
    botao->setJustifyContent(brls::JustifyContent::CENTER);
    botao->setPadding(12, 22, 12, 22);
    botao->setMarginTop(22);
    botao->setCornerRadius(11);
    botao->setBackgroundColor(nvgRGB(195, 91, 255));
    botao->setFocusable(true);
    auto* rot = texto("Atualizar agora", 15, nvgRGB(255, 255, 255), 600);
    botao->addView(rot);
    modal->addView(botao);
    this->foco = botao;

    auto* estado = texto("", 13, nvgRGB(107, 111, 120), 400);
    estado->setMarginTop(12);
    modal->addView(estado);

    auto* rodape = new brls::Box(brls::Axis::ROW);
    rodape->setMarginTop(16);
    rodape->addView(dica("B", "Depois"));
    rodape->addView(dica("A", "Atualizar"));
    modal->addView(rodape);

    auto ocupado = std::make_shared<bool>(false);
    botao->registerClickAction([this, rot, estado, ocupado](brls::View*) {
        if (*ocupado) return true;
        *ocupado = true;
        rot->setText("Baixando…");
        Config cfg = this->cfg;
        InfoAtualizacao info = this->info;
        brls::async([cfg, info, rot, estado, ocupado]() {
            auto erro = baixarEConferir(cfg, info, [estado](float f) {
                brls::sync([estado, f]() { estado->setText("Baixando… " + std::to_string((int)(f * 100)) + "%"); });
            });
            brls::sync([erro, rot, estado, ocupado]() {
                if (!erro.empty())
                {
                    *ocupado = false;
                    rot->setText("Tentar de novo");
                    estado->setText(erro);
                    return;
                }
                rot->setText("Reabrindo…");
                estado->setText("Baixado e conferido. Instalando e reabrindo…");
#ifdef __SWITCH__
                std::string novo = std::string(NRO) + ".new";
                envSetNextLoad(novo.c_str(), (novo + " --aplicar-atualizacao").c_str());   // etapa 2 troca o mochi.nro
#endif
                brls::delay(900, []() { brls::Application::quit(); });
            });
        });
        return true;
    });
    fundo->registerAction("Depois", brls::ControllerButton::BUTTON_B, [ocupado](brls::View*) {
        if (!*ocupado) brls::Application::popActivity();
        return true;
    }, true);
    return fundo;
}

void AtualizarActivity::onContentAvailable()
{
    if (this->foco) brls::Application::giveFocus(this->foco);
}
