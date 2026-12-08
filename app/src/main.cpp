#include <borealis.hpp>
#include <cstdlib>
#ifdef __SWITCH__
#include <switch.h>
#endif
#include "atualizacao.hpp"
#include "fila.hpp"
#include "home_activity.hpp"
#include "instalar_activity.hpp"

int main(int argc, char* argv[])
{
    if (aplicarAtualizacaoPendente(argc, argv)) return 0;   // veio só trocar o mochi.nro e reabrir
    limparRestosAtualizacao();
#ifdef __SWITCH__
    nxlinkStdio(); // logs no Mac com: nxlink -s mochi.nro
#endif
    brls::Logger::setLogLevel(brls::LogLevel::LOG_INFO);
    printf("[mochi] main iniciou\n");
    brls::Platform::APP_LOCALE_DEFAULT = brls::LOCALE_AUTO;
    if (!brls::Application::init())
    {
        brls::Logger::error("Não foi possível iniciar o Borealis");
        return EXIT_FAILURE;
    }
    brls::Application::createWindow("Mochi");
    brls::Application::getPlatform()->setThemeVariant(brls::ThemeVariant::LIGHT);
    // Foco em lilás (cor do Mochi)
    for (auto* tema : { &brls::Theme::getLightTheme(), &brls::Theme::getDarkTheme() })
    {
        tema->addColor("brls/highlight/color1", nvgRGB(195, 91, 255));
        tema->addColor("brls/highlight/color2", nvgRGB(195, 91, 255));
        tema->addColor("brls/click_pulse", nvgRGBA(195, 91, 255, 38));
    }
    brls::Application::setGlobalQuit(true);
    brls::Application::pushActivity(new HomeActivity());
#ifndef __SWITCH__
    if (getenv("MOCHI_DEMO_MODAL"))
        brls::delay(2500, []() { brls::Application::pushActivity(new InstalarActivity("Pokémon Quest", std::string(BRLS_RESOURCES) + "img/games/g0-capa.jpg", 276000000, 2, [](int) {})); });
#endif
    while (brls::Application::mainLoop())
        ;
    filaParar();   // para o download em andamento antes de sair (senão o app cai ao fechar)
    return EXIT_SUCCESS;
}
