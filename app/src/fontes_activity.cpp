#include "fontes_activity.hpp"
#include "componentes.hpp"
#include "config.hpp"
#include "fonte.hpp"
#include "fonte_computador.hpp"
#include "http.hpp"
#include "versao.hpp"
#include <cstdio>
#include <cctype>

static const NVGcolor LILAS_F = nvgRGB(195, 91, 255);

struct FontesActivity::Estado
{
    Config cfg;
    brls::Label *valServidor = nullptr, *valToken = nullptr, *status = nullptr, *detalhe = nullptr;
    CaixaFoco *linhaServidor = nullptr, *linhaToken = nullptr, *linhaTestar = nullptr;
    bool testando = false;
    int geracao = 0;   // descarta resultado de teste antigo se a tela fechou ou o endereço mudou
};

static std::string codificarUrl(const std::string& s)
{
    std::string o;
    char b[4];
    for (unsigned char c : s)
    {
        if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') o += (char)c;
        else { snprintf(b, sizeof b, "%%%02X", c); o += b; }
    }
    return o;
}

static std::string mascarar(const std::string& t)
{
    if (t.empty()) return "Não definido";
    return std::string(std::min<size_t>(t.size(), 12), '*');
}

static CaixaFoco* linha(const std::string& rotulo, brls::Label*& valor, const std::string& v)
{
    auto* c = new CaixaFoco();
    c->setAxis(brls::Axis::ROW);
    c->setAlignItems(brls::AlignItems::CENTER);
    c->setJustifyContent(brls::JustifyContent::SPACE_BETWEEN);
    c->setHeight(50);
    c->setPadding(0, 16, 0, 16);
    c->setCornerRadius(10);
    c->setFocusable(true);
    c->setMarginBottom(8);
    c->addView(texto(rotulo, 15, nvgRGB(10, 12, 16), 400));
    valor = texto(v, 14, nvgRGB(122, 53, 168), 600);
    c->addView(valor);
    return c;
}

static void testar(FontesActivity::Estado* e)
{
    if (e->testando) return;
    if (e->cfg.servidor.empty())
    {
        e->status->setText("Sem endereço");
        e->detalhe->setText("Defina o endereço do Mochi Server para testar a conexão.");
        return;
    }
    e->testando = true;
    int gen = ++e->geracao;
    e->status->setText("Testando…");
    e->status->setTextColor(nvgRGB(107, 111, 120));
    e->detalhe->setText(e->cfg.servidor);
    Config cfg = e->cfg;
    brls::async([e, cfg, gen]() {
        auto r = httpGet(cfg.servidor + "/app/version.json" + (cfg.token.empty() ? "" : "?token=" + codificarUrl(cfg.token)), 8);
        brls::sync([e, gen, r]() {
            if (gen != e->geracao) return;   // a tela fechou ou o endereço mudou
            e->testando = false;
            if (r.status == 200)
            {
                e->status->setText("Conectado");
                e->status->setTextColor(nvgRGB(30, 140, 80));
                e->detalhe->setText("Mochi Server encontrado em " + e->cfg.servidor);
            }
            else if (r.status == 401 || r.status == 403)
            {
                e->status->setText("Token recusado");
                e->status->setTextColor(nvgRGB(200, 60, 60));
                e->detalhe->setText("O servidor pede um token diferente.");
            }
            else
            {
                e->status->setText("Sem conexão");
                e->status->setTextColor(nvgRGB(200, 60, 60));
                e->detalhe->setText("Confira o endereço e se o Mochi Server está aberto no computador, na mesma rede.");
            }
        });
    });
}

static void editar(FontesActivity::Estado* e, bool token)
{
    std::string atual = token ? e->cfg.token : e->cfg.servidor;
    brls::Application::getImeManager()->openForText([e, token](std::string t) {
        while (!t.empty() && (t.back() == ' ' || t.back() == '\n')) t.pop_back();
        while (!t.empty() && t.front() == ' ') t.erase(t.begin());
        if (!token)
        {
            while (!t.empty() && t.back() == '/') t.pop_back();
            if (!t.empty() && t.rfind("http://", 0) != 0 && t.rfind("https://", 0) != 0) t = "http://" + t;
            e->cfg.servidor = t;
            e->valServidor->setText(t.empty() ? "Não definido" : t);
        }
        else
        {
            e->cfg.token = t;
            e->valToken->setText(mascarar(t));
        }
        e->geracao++;
        e->testando = false;
        if (!salvarConfig(e->cfg))
        {
            e->status->setText("Não consegui gravar");
            e->status->setTextColor(nvgRGB(200, 60, 60));
            e->detalhe->setText("Falha ao salvar sdmc:/config/mochi/config.json.");
            return;
        }
        testar(e);
    }, token ? "Token do servidor" : "Endereço do Mochi Server",
       token ? "Deixe vazio se o servidor não usa token" : "Ex.: http://192.168.0.10:8080", 128, atual);
}

brls::View* FontesActivity::createContentView()
{
    this->estado = new Estado();
    Estado* e = this->estado;
    e->cfg = carregarConfig();

    auto* moldura = new brls::Box(brls::Axis::COLUMN);
    moldura->setBackgroundColor(nvgRGB(0, 0, 0));
    moldura->setPadding(15, 15, 35, 16);
    auto* root = new brls::Box(brls::Axis::COLUMN);
    root->setGrow(1);
    root->setBackgroundColor(nvgRGB(255, 255, 255));
    root->setCornerRadius(14);
    root->setClipsToBounds(true);
    moldura->addView(root);

    auto* topo = new brls::Box(brls::Axis::ROW);
    topo->setPositionType(brls::PositionType::ABSOLUTE);
    topo->setPositionTop(42);
    topo->setPositionLeft(45);
    auto* logo = texto("mochi", 24, LILAS_F, 0);
    logo->setMarginRight(10);
    topo->addView(logo);
    topo->addView(texto("v" MOCHI_VERSAO, 12.5f, nvgRGB(160, 160, 160), 0));
    root->addView(topo);

    auto* hbox = new brls::Box(brls::Axis::ROW);
    hbox->setPositionType(brls::PositionType::ABSOLUTE);
    hbox->setPositionLeft(45);
    hbox->setPositionTop(108);
    hbox->addView(texto("Fontes", 22, nvgRGB(10, 12, 16), 0));
    root->addView(hbox);
    auto* sbox = new brls::Box(brls::Axis::ROW);
    sbox->setPositionType(brls::PositionType::ABSOLUTE);
    sbox->setPositionLeft(45);
    sbox->setPositionTop(146);
    sbox->addView(texto("De onde o Mochi pega a biblioteca de jogos", 14, nvgRGB(107, 111, 120), 400));
    root->addView(sbox);

    auto* col = new brls::Box(brls::Axis::COLUMN);
    col->setPositionType(brls::PositionType::ABSOLUTE);
    col->setPositionLeft(45);
    col->setPositionTop(196);
    col->setWidth(640);

    auto* sec = texto("COMPUTADOR (MOCHI SERVER)", 12.5f, nvgRGB(138, 141, 150), 600);
    sec->setMarginBottom(8);
    sec->setMarginLeft(4);
    col->addView(sec);

    e->linhaServidor = linha("Endereço", e->valServidor, e->cfg.servidor.empty() ? "Não definido" : e->cfg.servidor);
    e->linhaToken = linha("Token", e->valToken, mascarar(e->cfg.token));
    e->linhaTestar = linha("Testar conexão", e->status, "Testar");
    col->addView(e->linhaServidor);
    col->addView(e->linhaToken);
    col->addView(e->linhaTestar);

    e->detalhe = texto("Abra o Mochi Server no computador e use o endereço mostrado nele.", 13.5f, nvgRGB(107, 111, 120), 400);
    e->detalhe->setSingleLine(false);
    e->detalhe->setWidth(620);
    e->detalhe->setMarginTop(8);
    e->detalhe->setMarginLeft(4);
    col->addView(e->detalhe);
    root->addView(col);

    e->linhaServidor->registerClickAction([e](brls::View*) { editar(e, false); return true; });
    e->linhaToken->registerClickAction([e](brls::View*) { editar(e, true); return true; });
    e->linhaTestar->registerClickAction([e](brls::View*) { testar(e); return true; });

    auto* dicas = new brls::Box(brls::Axis::ROW);
    dicas->setPositionType(brls::PositionType::ABSOLUTE);
    dicas->setPositionLeft(45);
    dicas->setPositionBottom(22);
    dicas->addView(dica("A", "Alterar"));
    auto* b = dica("B", "Voltar");
    b->setMarginLeft(26);
    dicas->addView(b);
    root->addView(dicas);

    moldura->registerAction("Voltar", brls::ControllerButton::BUTTON_B, [this](brls::View*) { brls::Application::popActivity(brls::TransitionAnimation::FADE, this->aoSair); return true; }, true);
    return moldura;
}

void FontesActivity::onContentAvailable()
{
    if (!this->estado) return;
    brls::Application::giveFocus(this->estado->linhaServidor);
    if (!this->estado->cfg.servidor.empty()) testar(this->estado);
}
