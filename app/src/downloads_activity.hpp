#pragma once
#include <borealis.hpp>

// Tela de Downloads (botão X na Home): lista a fila do Mochi Service com barra de progresso.
class DownloadsActivity : public brls::Activity
{
  public:
    brls::View* createContentView() override;
    void onContentAvailable() override;
    ~DownloadsActivity() override;

    struct Estado;
    Estado* estado = nullptr;
};
