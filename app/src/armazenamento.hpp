#pragma once

struct Espaco
{
    double livre = 0, total = 0;   // bytes (total 0 = indisponível)
};

Espaco espacoCartaoSD();
Espaco espacoMemoriaInterna();
