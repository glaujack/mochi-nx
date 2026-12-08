#!/usr/bin/env python3
"""Mochi Server (protótipo): serve uma pasta de jogos de Switch para o app Mochi, pela rede local.

  - GET /index.json            lista os jogos (nome, Title ID, versão, tamanho, caminho)
  - GET /files/<caminho>       baixa um arquivo, com suporte a Range (206) para instalar jogos grandes aos pedaços

Uso:  python3 mochi_server.py [/caminho/da/pasta] [--porta 8080] [--token SEGREDO] [--sem-janela]
A janela de gerenciamento abre em http://localhost:PORTA/ (só acessível neste computador).
Configuração salva em ~/.mochi-server.json.
Só usa a biblioteca padrão do Python. Pensado para a rede local: não exponha na internet.
"""
import argparse
import json
import mimetypes
import os
import platform
import re
import socket
import subprocess
import sys
import threading
import time
import urllib.parse
import webbrowser
from http import HTTPStatus
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

JOGO_EXT = (".nsp", ".nsz", ".xci", ".xcz")
RE_TID = re.compile(r"\[([0-9A-Fa-f]{16})\]")
RE_VER = re.compile(r"\[v(\d+)\]")
RE_TAGS = re.compile(r"\[[^\]]*\]|\([^)]*\)")

_cache = {"quando": 0, "dados": None}
_trava = threading.Lock()


def limpar_titulo(nome):
    base = os.path.splitext(nome)[0]
    t = RE_TAGS.sub(" ", base)
    return re.sub(r"\s+", " ", t).strip(" -_.")


def tipo_do_titulo(tid):
    """Pelo Title ID: ...000 base, ...800 update, demais (…001–FFF) DLC."""
    sufixo = tid[-3:].upper()
    if sufixo == "000":
        return "base"
    if sufixo == "800":
        return "update"
    return "dlc"


def varrer(raiz):
    jogos = []
    for pasta, _, arquivos in os.walk(raiz):
        for nome in sorted(arquivos):
            if nome.startswith("."):
                continue
            caminho = os.path.join(pasta, nome)
            rel = os.path.relpath(caminho, raiz).replace(os.sep, "/")
            ext = os.path.splitext(nome)[1].lower()
            try:
                tam = os.path.getsize(caminho)
            except OSError:
                continue
            if ext in JOGO_EXT:
                tid = RE_TID.search(nome)
                ver = RE_VER.search(nome)
                tid = tid.group(1).upper() if tid else None
                jogos.append({
                    "arquivo": rel, "titulo": limpar_titulo(nome), "titleId": tid,
                    "tipo": tipo_do_titulo(tid) if tid else "desconhecido",
                    "versao": int(ver.group(1)) if ver else None, "formato": ext[1:], "tamanho": tam,
                    "antigo": "old update" in rel.lower() or "old firmware" in rel.lower(),
                })
    return {"versao": 1, "gerado": int(time.time()), "jogos": jogos}


def indice(raiz, max_idade=30):
    if not raiz:  # primeiro uso: ainda sem pasta escolhida
        return {"versao": 1, "gerado": int(time.time()), "jogos": []}
    with _trava:
        if _cache["dados"] is None or time.time() - _cache["quando"] > max_idade:
            _cache.update(quando=time.time(), dados=varrer(raiz))
        return _cache["dados"]


CONFIG = os.path.expanduser("~/.mochi-server.json")
UI = os.path.join(os.path.dirname(os.path.abspath(__file__)), "ui")


def ler_config():
    try:
        return json.load(open(CONFIG))
    except (OSError, ValueError):
        return {}


def gravar_config(c):
    with open(CONFIG, "w") as f:
        json.dump(c, f, indent=1)
    os.chmod(CONFIG, 0o600)


# ---- biblioteca agrupada por jogo (base + updates + DLC) com dados do IGDB, se houver credenciais
try:
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "tools"))
    import igdb_lookup as IGDB
    if not os.path.exists(IGDB.CRED):
        IGDB = None
except Exception:
    IGDB = None

_igdb = {}  # titulo -> resultado | None (em andamento) | False (sem dados)
_igdb_fila = set()


def _buscar_igdb(titulo):
    try:
        r = IGDB.lookup(titulo)
        _igdb[titulo] = r if r.get("achou") else False
    except Exception:
        _igdb[titulo] = False
    finally:
        _igdb_fila.discard(titulo)


def agrupar(dados):
    grupos = {}
    for j in dados["jogos"]:
        if j["antigo"] or not j["titleId"]:
            continue
        tid = j["titleId"]
        chave = tid[:13]
        if j["tipo"] == "dlc":
            chave = "%013X" % (int(chave, 16) - 1)
        g = grupos.setdefault(chave, {"titulo": j["titulo"], "base": False, "updates": 0, "ultimoUpdate": None, "dlcs": 0,
                                      "tamanhoTotal": 0, "formatos": set(), "arquivos": []})
        g["tamanhoTotal"] += j["tamanho"]
        g["formatos"].add(j["formato"])
        g["arquivos"].append({"arquivo": j["arquivo"], "tamanho": j["tamanho"], "tipo": j["tipo"], "versao": j["versao"], "formato": j["formato"]})
        if j["tipo"] == "base":
            g["base"] = True
            g["titulo"] = j["titulo"]
        elif j["tipo"] == "update":
            g["updates"] += 1
            if j["versao"] is not None and (g["ultimoUpdate"] is None or j["versao"] > g["ultimoUpdate"]):
                g["ultimoUpdate"] = j["versao"]
        elif j["tipo"] == "dlc":
            g["dlcs"] += 1
    out = []
    for chave, g in sorted(grupos.items(), key=lambda kv: kv[1]["titulo"].lower()):
        g["formatos"] = sorted(g["formatos"])
        g["id"] = chave
        out.append(g)
    return out


def biblioteca(raiz):
    jogos = agrupar(indice(raiz))
    pendentes = 0
    for g in jogos:
        if IGDB is None:
            continue
        r = _igdb.get(g["titulo"])
        if r is None and g["titulo"] not in _igdb_fila:
            _igdb_fila.add(g["titulo"])
            _igdb[g["titulo"]] = None
            threading.Thread(target=_buscar_igdb, args=(g["titulo"],), daemon=True).start()
        r = _igdb.get(g["titulo"])
        if r is None:
            pendentes += 1
        elif r:
            g["nome"], g["capa"], g["ano"], g["nota"] = r["nome"], r["capa"], r["ano"], r["nota"]
            g["banner"] = r.get("banner")
            g["generos"] = r.get("generos") or []
            g["sinopse"] = r.get("sinopse") or ""
            g["popularidade"] = r.get("popularidade") or 0
            g["lancamento"] = r.get("lancamento") or 0
            g["similares"] = [{"nome": x.get("nome"), "capa": (x.get("capa") or "").replace("t_cover_big_2x", "t_cover_big")}
                              for x in (r.get("similares") or [])[:5]]
    return {"jogos": jogos, "pendentes": pendentes, "igdb": IGDB is not None}


def escolher_pasta():
    sis = platform.system()
    try:
        if sis == "Darwin":
            r = subprocess.run(["osascript", "-e", 'POSIX path of (choose folder with prompt "Pasta dos jogos do Mochi")'],
                               capture_output=True, text=True, timeout=300)
            return r.stdout.strip() if r.returncode == 0 else ""
        if sis == "Windows":
            ps = ("Add-Type -AssemblyName System.Windows.Forms;$d=New-Object System.Windows.Forms.FolderBrowserDialog;"
                  "if($d.ShowDialog() -eq 'OK'){$d.SelectedPath}")
            r = subprocess.run(["powershell", "-NoProfile", "-Command", ps], capture_output=True, text=True, timeout=300)
            return r.stdout.strip()
    except (OSError, subprocess.SubprocessError):
        pass
    raise RuntimeError("sem seletor de pasta neste sistema")


def arquivo_app():
    """mochi.nro que este servidor oferece para o app se atualizar (MOCHI_APP_NRO ou ../dist/mochi.nro)."""
    cand = os.environ.get("MOCHI_APP_NRO") or os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "dist", "mochi.nro")
    return cand if os.path.isfile(cand) else None


_cache_sha = {}


def sha256_app(caminho):
    import hashlib
    chave = (caminho, os.path.getmtime(caminho), os.path.getsize(caminho))
    if chave not in _cache_sha:
        h = hashlib.sha256()
        with open(caminho, "rb") as f:
            for bloco in iter(lambda: f.read(1 << 20), b""):
                h.update(bloco)
        _cache_sha.clear()
        _cache_sha[chave] = h.hexdigest()
    return _cache_sha[chave]


class Handler(BaseHTTPRequestHandler):
    server_version = "MochiServer/0.1"
    protocol_version = "HTTP/1.1"

    def log_message(self, fmt, *args):
        sys.stderr.write("%s %s\n" % (self.address_string(), fmt % args))

    # ---- utilidades
    def _erro(self, codigo, msg=""):
        corpo = msg.encode()
        self.send_response(codigo)
        self.send_header("Content-Type", "text/plain; charset=utf-8")
        self.send_header("Content-Length", str(len(corpo)))
        self.end_headers()
        if self.command != "HEAD":
            self.wfile.write(corpo)

    def _autorizado(self):
        tk = self.server.token
        if not tk:
            return True
        q = urllib.parse.parse_qs(urllib.parse.urlsplit(self.path).query)
        return self.headers.get("X-Mochi-Token") == tk or q.get("token", [""])[0] == tk

    def _caminho_seguro(self, rel):
        if not self.server.raiz:
            return None
        raiz = os.path.realpath(self.server.raiz)
        alvo = os.path.realpath(os.path.join(raiz, rel))
        if alvo != raiz and not alvo.startswith(raiz + os.sep):
            return None
        return alvo if os.path.isfile(alvo) else None

    # ---- métodos
    def do_HEAD(self):
        self._tratar()

    def do_GET(self):
        self._tratar()

    def _local(self):
        return self.client_address[0] in ("127.0.0.1", "::1", "::ffff:127.0.0.1")

    def _json(self, obj, codigo=200):
        corpo = json.dumps(obj, ensure_ascii=False).encode()
        self.send_response(codigo)
        self.send_header("Content-Type", "application/json; charset=utf-8")
        self.send_header("Content-Length", str(len(corpo)))
        self.end_headers()
        if self.command != "HEAD":
            self.wfile.write(corpo)

    def do_POST(self):
        rota = urllib.parse.unquote(urllib.parse.urlsplit(self.path).path)
        if not rota.startswith("/admin/api/") or not self._local():
            return self._erro(HTTPStatus.FORBIDDEN, "só neste computador")
        n = int(self.headers.get("Content-Length") or 0)
        try:
            corpo = json.loads(self.rfile.read(n) or b"{}")
        except ValueError:
            return self._json({"erro": "JSON inválido"}, 400)
        srv = self.server
        if rota.endswith("/config"):
            if "pasta" in corpo:
                nova = os.path.abspath(os.path.expanduser(corpo["pasta"]))
                if not os.path.isdir(nova):
                    return self._json({"erro": "Pasta não encontrada"}, 400)
                srv.raiz = nova
            if "token" in corpo:
                srv.token = str(corpo["token"])
            gravar_config({"pasta": srv.raiz, "token": srv.token, "porta": srv.server_port})
            _cache["dados"] = None
            return self._json({"ok": True})
        if rota.endswith("/escolher-pasta"):
            try:
                pasta = escolher_pasta()
            except RuntimeError as e:
                return self._json({"erro": str(e)}, 501)
            if pasta and os.path.isdir(pasta):
                srv.raiz = pasta
                gravar_config({"pasta": srv.raiz, "token": srv.token, "porta": srv.server_port})
                _cache["dados"] = None
            return self._json({"pasta": pasta})
        if rota.endswith("/reler"):
            _cache["dados"] = None
            return self._json({"ok": True})
        self._erro(HTTPStatus.NOT_FOUND, "rota desconhecida")

    def _admin(self, rota):
        if not self._local():
            return self._erro(HTTPStatus.FORBIDDEN, "a janela de gerenciamento só abre neste computador")
        if rota == "/admin/api/status":
            d = indice(self.server.raiz)
            fw = "Se o Switch não conectar, permita conexões de entrada para o Python no Firewall do macOS." if platform.system() == "Darwin" else ""
            return self._json({"endereco": f"http://{ip_local()}:{self.server.server_port}", "pasta": self.server.raiz or "", "configurado": bool(self.server.raiz),
                               "token": self.server.token, "jogos": len([j for j in d["jogos"] if not j["antigo"]]),
                               "firewall": fw})
        if rota == "/admin/api/biblioteca":
            return self._json(biblioteca(self.server.raiz))
        return self._erro(HTTPStatus.NOT_FOUND, "rota desconhecida")

    def _estatico(self, rel):
        alvo = os.path.realpath(os.path.join(UI, rel))
        if not alvo.startswith(os.path.realpath(UI) + os.sep) or not os.path.isfile(alvo):
            return self._erro(HTTPStatus.NOT_FOUND, "não encontrado")
        tipo = mimetypes.guess_type(alvo)[0] or "application/octet-stream"
        dados = open(alvo, "rb").read()
        self.send_response(200)
        self.send_header("Content-Type", tipo)
        self.send_header("Content-Length", str(len(dados)))
        self.send_header("Cache-Control", "max-age=3600")
        self.end_headers()
        if self.command != "HEAD":
            self.wfile.write(dados)

    def _tratar(self):
        partes = urllib.parse.urlsplit(self.path)
        rota = urllib.parse.unquote(partes.path)
        if rota == "/" or rota.startswith("/ui/") or rota.startswith("/admin/"):
            if not self._local():
                return self._erro(HTTPStatus.FORBIDDEN, "a janela de gerenciamento só abre neste computador")
            if rota == "/":
                return self._estatico("index.html")
            if rota.startswith("/ui/"):
                return self._estatico(rota[4:])
            return self._admin(rota)
        if not self._autorizado():
            return self._erro(HTTPStatus.UNAUTHORIZED, "token inválido")
        if rota in ("/app/version.json", "/app/mochi.nro"):
            nro = arquivo_app()
            if not nro:
                return self._erro(HTTPStatus.NOT_FOUND, "nenhuma versão do app publicada neste servidor")
            if rota == "/app/mochi.nro":
                return self._enviar_arquivo(nro)
            return self._json({"sha256": sha256_app(nro), "tamanho": os.path.getsize(nro)})
        if rota == "/library.json":
            b = biblioteca(self.server.raiz)
            return self._json({"versao": 1, "jogos": b["jogos"], "pendentes": b["pendentes"]})
        if rota == "/index.json":
            corpo = json.dumps(indice(self.server.raiz), ensure_ascii=False).encode()
            self.send_response(200)
            self.send_header("Content-Type", "application/json; charset=utf-8")
            self.send_header("Content-Length", str(len(corpo)))
            self.end_headers()
            if self.command != "HEAD":
                self.wfile.write(corpo)
            return
        if rota.startswith("/files/"):
            rel = rota.split("/", 2)[2]
            alvo = self._caminho_seguro(rel)
            if not alvo:
                return self._erro(HTTPStatus.NOT_FOUND, "arquivo não encontrado")
            return self._enviar_arquivo(alvo)
        self._erro(HTTPStatus.NOT_FOUND, "rota desconhecida")

    def _enviar_arquivo(self, alvo):
        tam = os.path.getsize(alvo)
        ini, fim, codigo = 0, tam - 1, 200
        rng = self.headers.get("Range")
        if rng:
            m = re.fullmatch(r"bytes=(\d*)-(\d*)", rng.strip())
            if not m or (m.group(1) == "" and m.group(2) == ""):
                self.send_response(416)
                self.send_header("Content-Range", f"bytes */{tam}")
                self.send_header("Content-Length", "0")
                self.end_headers()
                return
            if m.group(1) == "":  # últimos N bytes
                ini = max(0, tam - int(m.group(2)))
            else:
                ini = int(m.group(1))
                if m.group(2):
                    fim = min(int(m.group(2)), tam - 1)
            if ini >= tam or ini > fim:
                self.send_response(416)
                self.send_header("Content-Range", f"bytes */{tam}")
                self.send_header("Content-Length", "0")
                self.end_headers()
                return
            codigo = 206
        n = fim - ini + 1
        self.send_response(codigo)
        self.send_header("Content-Type", "application/octet-stream")
        self.send_header("Accept-Ranges", "bytes")
        self.send_header("Content-Length", str(n))
        if codigo == 206:
            self.send_header("Content-Range", f"bytes {ini}-{fim}/{tam}")
        self.end_headers()
        if self.command == "HEAD":
            return
        try:
            with open(alvo, "rb") as f:
                f.seek(ini)
                resta = n
                while resta > 0:
                    bloco = f.read(min(1 << 20, resta))
                    if not bloco:
                        break
                    self.wfile.write(bloco)
                    resta -= len(bloco)
        except (BrokenPipeError, ConnectionResetError):
            pass


def ip_local():
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    try:
        s.connect(("10.255.255.255", 1))
        return s.getsockname()[0]
    except OSError:
        return "127.0.0.1"
    finally:
        s.close()


def main():
    ap = argparse.ArgumentParser(description="Mochi Server (protótipo)")
    ap.add_argument("pasta", nargs="?", help="pasta dos jogos (se omitida, usa a última escolhida)")
    ap.add_argument("--porta", type=int, default=None)
    ap.add_argument("--token", default=None, help="exige este token (cabeçalho X-Mochi-Token ou ?token=)")
    ap.add_argument("--sem-janela", action="store_true", help="não abrir o navegador")
    a = ap.parse_args()
    cfg = ler_config()
    pasta = a.pasta or cfg.get("pasta")  # sem pasta = primeiro uso: a janela pede para escolher
    raiz = os.path.abspath(os.path.expanduser(pasta)) if pasta else None
    if raiz and not os.path.isdir(raiz):
        print("Pasta não encontrada, escolha de novo na janela:", raiz)
        raiz = None
    porta = a.porta or cfg.get("porta") or 8080
    token = a.token if a.token is not None else cfg.get("token", "")
    srv = ThreadingHTTPServer(("0.0.0.0", porta), Handler)
    srv.raiz, srv.token = raiz, token
    gravar_config({"pasta": raiz, "token": token, "porta": porta})
    d = indice(raiz)
    print(f"Mochi Server: {len(d['jogos'])} arquivo(s) de jogo em {raiz or '(pasta ainda não escolhida)'}")
    print(f"No Mochi, use o endereço:  http://{ip_local()}:{porta}" + ("   (com token)" if token else ""))
    print(f"Janela de gerenciamento:   http://localhost:{porta}/")
    if not a.sem_janela:
        threading.Timer(0.8, lambda: webbrowser.open(f"http://localhost:{porta}/")).start()
    try:
        srv.serve_forever()
    except KeyboardInterrupt:
        print("\nEncerrado.")


if __name__ == "__main__":
    main()
