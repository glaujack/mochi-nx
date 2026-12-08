# Mochi

Aplicativo homebrew para Nintendo Switch (libnx + [Borealis](https://github.com/xfangfang/borealis), 1280×720) que navega uma biblioteca
servida pelo **Mochi Server**, um servidor HTTP leve para Mac/Windows/Linux, e baixa os arquivos para o cartão SD, com fila, pausa,
retomada e atualização automática do próprio app.

> Estado: protótipo em desenvolvimento. O instalador de conteúdo (`app/src/instalador.cpp`) é apenas um stub.

## Estrutura

| Pasta | O que é |
|---|---|
| `app/` | App do Switch (C++20, CMake). Também compila para Mac (`build_mac`) para testar a interface. |
| `app/patches/` | Ajustes locais no Borealis (buffers TCP maiores: sobem o download de ~0,6 para ~5 MB/s). |
| `server/` | Mochi Server (Python, só biblioteca padrão) + interface de gerenciamento em `server/ui/`. |
| `tools/` | Scripts de apoio (consulta ao IGDB, instalação do devkitPro). |
| `service/mochi_svc/` | Sysmodule de download em segundo plano, **arquivado** (não faz parte do build). |

## Como compilar

```sh
git clone --recursive <este repositório>
git -C app/lib/borealis apply ../../patches/borealis-buffers-tcp.patch   # uma vez

# Switch (devkitPro + devkitA64)
export DEVKITPRO=/opt/devkitpro PATH=$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH
cd app && mkdir -p build_switch && cd build_switch && cmake .. && make mochi.nro

# Mac (para ver a interface)
cd app && mkdir -p build_mac && cd build_mac && cmake .. && make -j8
```

O app procura a fonte *copo copo* (logo e títulos) em `app/resources/fonts_app/copocopo-BlackExtended.ttf`. Ela **não** está no
repositório por questão de licença: sem o arquivo, o app usa a fonte padrão.

## Mochi Server

```sh
python3 server/mochi_server.py /caminho/da/pasta --porta 8080
```

A janela de gerenciamento abre em `http://localhost:8080/` (só neste computador). Para capas e sinopses o servidor consulta o IGDB
com as **suas** credenciais da Twitch (`~/.mochi-igdb.json`, fora do repositório). O servidor também publica o `dist/mochi.nro`
(`/app/version.json`), e o app se atualiza sozinho ao abrir.

## Configuração do app

`sdmc:/config/mochi/config.json`, por exemplo `{"servidor":"http://192.168.0.10:8080"}`. Os downloads ficam em
`sdmc:/mochi/downloads/<jogo>/`. Cartões em FAT32 não aceitam arquivo maior que 4 GB.

## Licença

O código do Mochi é distribuído sob a [licença MIT](LICENSE). Componentes de terceiros mantêm as próprias licenças:

- [Borealis](https://github.com/xfangfang/borealis): Apache-2.0
- [JSON for Modern C++](https://github.com/nlohmann/json) (`json.hpp`): MIT
- Fonte [Inter](https://github.com/rsms/inter): SIL Open Font License 1.1 (`LICENSE-Inter.txt` junto dos arquivos)
- Material Icons: Apache-2.0
- Certificados raiz (`cacert.pem`, do projeto curl a partir da Mozilla): MPL 2.0
