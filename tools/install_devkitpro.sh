#!/bin/bash
# Mochi: instala o devkitPro (toolchain do Switch) no disco do sistema.
# Rode no app Terminal (precisa pedir a senha de administrador):  bash ~/projects/mochi/tools/install_devkitpro.sh
set -e
PKG=/private/tmp/claude-501/s/631767544643/scratchpad/dkp/devkitpro-pacman-installer.pkg

echo "1/3 Removendo a tentativa anterior (link e cópia que falhou no oficina)..."
if [ -L /opt/devkitpro ]; then sudo rm /opt/devkitpro; fi
if [ -d /Volumes/oficina/devkitpro ]; then sudo rm -rf /Volumes/oficina/devkitpro; fi

echo "2/3 Instalando o dkp-pacman..."
sudo installer -pkg "$PKG" -target /

echo "3/3 Baixando o toolchain do Switch (switch-dev)..."
sudo dkp-pacman -S --noconfirm switch-dev

echo
echo "Pronto. Volte à sessão do Claude e avise; falta só mover para o oficina."
ls /opt/devkitpro
