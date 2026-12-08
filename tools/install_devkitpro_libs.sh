#!/bin/bash
# Mochi: traz o devkitPro de volta para /opt/devkitpro (disco do sistema) e instala as bibliotecas de interface/rede.
# O pacman não aceita /opt/devkitpro como link simbólico. Rode no app Terminal:  bash ~/projects/mochi/tools/install_devkitpro_libs.sh
set -e
ORIGEM=/Volumes/oficina/devkitpro

if [ -L /opt/devkitpro ]; then
  echo "1/3 Copiando $ORIGEM para /opt/devkitpro (uns 600 MB)..."
  [ -d "$ORIGEM/pacman" ] || { echo "Erro: $ORIGEM não está montado/completo"; exit 1; }
  sudo rm /opt/devkitpro
  sudo mkdir /opt/devkitpro
  sudo rsync -a --exclude='S.gpg-agent*' "$ORIGEM"/ /opt/devkitpro/
else
  echo "1/3 /opt/devkitpro já é uma pasta de verdade, pulando a cópia."
fi

echo "2/3 Instalando bibliotecas..."
sudo dkp-pacman -S --noconfirm switch-glfw switch-mesa switch-glm switch-libdrm_nouveau switch-curl switch-zlib switch-mbedtls

echo "3/3 Conferindo..."
ls -ld /opt/devkitpro
ls /opt/devkitpro/portlibs/switch/lib | head -8
echo "Pronto. A cópia antiga continua em $ORIGEM (pode apagar depois que eu confirmar)."
