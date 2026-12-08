"""Mochi: do título do arquivo ao pôster, nota, gêneros (em português) e banner, via IGDB.

Protótipo da lógica que o app vai ter. Credenciais em ~/.mochi-igdb.json (client_id, client_secret); nunca imprimir.
Uso:  python3 -I igdb_lookup.py "The Legend of Zelda - Breath of the Wild"
"""
import datetime
import difflib
import json
import os
import re
import sys
import time
import unicodedata
import urllib.parse
import urllib.request

CRED = os.path.expanduser("~/.mochi-igdb.json")
CACHE = os.path.join(os.path.dirname(os.path.abspath(__file__)), ".igdb_cache.json")
SWITCH = 130  # plataforma Nintendo Switch no IGDB
MIN_SCORE = 0.62  # abaixo disso o app usa o pôster de reserva
MIN_SCORE_PORTE = 0.78  # mais rígido quando a busca não filtra por Switch

# Os 23 gêneros do IGDB (endpoint /genres), só traduzidos. O Mochi não inventa gêneros: usa apenas o campo `genres` de cada jogo.
GENRE_PT = {
    "Adventure": "Aventura", "Arcade": "Arcade", "Card & Board Game": "Cartas e tabuleiro", "Fighting": "Luta",
    "Hack and slash/Beat 'em up": "Hack and slash", "Indie": "Indie", "MOBA": "MOBA", "Music": "Música", "Pinball": "Pinball",
    "Platform": "Plataforma", "Point-and-click": "Point-and-click", "Puzzle": "Puzzle", "Quiz/Trivia": "Quiz", "Racing": "Corrida",
    "Real Time Strategy (RTS)": "Estratégia em tempo real", "Role-playing (RPG)": "RPG", "Shooter": "Tiro", "Simulator": "Simulação",
    "Sport": "Esportes", "Strategy": "Estratégia", "Tactical": "Tática", "Turn-based strategy (TBS)": "Estratégia por turnos",
    "Visual Novel": "Visual novel",
}
ORDEM = sorted(GENRE_PT.values(), key=lambda x: unicodedata.normalize("NFKD", x).encode("ascii", "ignore").decode().lower())


def _cred():
    c = json.load(open(CRED))
    return c["client_id"], c["client_secret"]


def _post(url, data=None, headers=None, raw=None):
    body = raw if raw is not None else urllib.parse.urlencode(data).encode()
    req = urllib.request.Request(url, data=body, headers=headers or {}, method="POST")
    with urllib.request.urlopen(req, timeout=30) as r:
        return json.loads(r.read())


_token = {}


def _headers():
    cid, sec = _cred()
    if not _token or _token["exp"] < time.time() + 60:
        t = _post("https://id.twitch.tv/oauth2/token", {"client_id": cid, "client_secret": sec, "grant_type": "client_credentials"})
        _token.update(tok=t["access_token"], exp=time.time() + t["expires_in"])
    return {"Client-ID": cid, "Authorization": "Bearer " + _token["tok"], "Accept": "application/json"}


# ---------- 1) limpar o título ----------
EDICOES = r"(digital |ultimate |complete |definitive |deluxe |special |collector'?s |standard |gold |game of the year |goty |enhanced )+edition|\bswitch 2 edition\b|\bnintendo switch\b"


def clean_title(raw):
    t = re.sub(r"\[[^\]]*\]", " ", raw)            # [Title ID], [NSW] ...
    t = re.sub(r"\([^)]*\)", " ", t)                # (native port), (homebrew ports) ...
    t = re.sub(r"\s+-\s+", ": ", t)                 # "Zelda - Breath of the Wild" -> "Zelda: Breath of the Wild"
    t = re.sub(r"\bv?\d+(\.\d+){1,3}\b", " ", t)    # versões 1.6.0
    t = re.sub(EDICOES, " ", t, flags=re.I)
    if t.count(",") >= 2 and len(t.split(",")[0].strip()) >= 6:
        t = t.split(",")[0]                          # "A, B, C" (vários jogos no mesmo nome): o primeiro
    return re.sub(r"\s+", " ", t).strip(" :-")


def _norm(s):
    s = unicodedata.normalize("NFKD", s).encode("ascii", "ignore").decode().lower()
    s = re.sub(r"[^a-z0-9 ]+", " ", s.replace("&", " and "))
    return re.sub(r"\s+", " ", s).strip()


def _score(query, name):
    a, b = _norm(query), _norm(name)
    if not a or not b:
        return 0
    base = difflib.SequenceMatcher(None, a, b).ratio()
    ta, tb = set(a.split()), set(b.split())
    cobertura = len(ta & tb) / len(ta) if ta else 0
    return 0.55 * base + 0.45 * cobertura


# ---------- 2) buscar e escolher ----------
FIELDS = ("name,first_release_date,total_rating,total_rating_count,summary,genres.name,themes.name,keywords.name,"
          "cover.image_id,artworks.image_id,screenshots.image_id,similar_games.name,similar_games.cover.image_id")


def _search(q, so_switch=True):
    q = q.replace('"', " ")
    onde = f"platforms = ({SWITCH}) & version_parent = null" if so_switch else "version_parent = null & parent_game = null"
    body = f'search "{q}"; fields {FIELDS}; where {onde}; limit 12;'
    time.sleep(0.3)  # IGDB: no máximo 4 pedidos por segundo
    return _post("https://api.igdb.com/v4/games", headers=_headers(), raw=body.encode())


def genres_pt(game):
    achados = {GENRE_PT[x["name"]] for x in game.get("genres", []) if x["name"] in GENRE_PT}
    return [g for g in ORDEM if g in achados]


def _img(i, tam):
    return f"https://images.igdb.com/igdb/image/upload/t_{tam}/{i}.jpg"


def lookup(raw):
    chave = _norm(raw)
    cache = json.load(open(CACHE)) if os.path.exists(CACHE) else {}
    if chave in cache:
        return cache[chave]
    limpo = clean_title(raw)
    candidatos = _search(limpo)
    if not candidatos:  # a busca do IGDB às vezes falha com o título inteiro: tenta consultas mais curtas
        palavras = limpo.replace(":", " ").split()
        for k in range(1, max(1, len(palavras) - 1)):
            candidatos = _search(" ".join(palavras[k:]))
            if candidatos:
                break
    if not candidatos and ":" in limpo:  # tenta só a parte depois dos dois pontos mais a série
        candidatos = _search(limpo.replace(":", " "))
    def escolher(lista):
        m, ms = None, 0
        for g in lista:
            sc = _score(limpo, g["name"]) + min(g.get("total_rating_count", 0), 500) / 500 * 0.08
            if sc > ms:
                m, ms = g, sc
        return m, ms
    melhor, melhor_s = escolher(candidatos)
    porte = False
    if not melhor or melhor_s < MIN_SCORE:  # porte nativo ou homebrew: usa a arte do jogo original, de qualquer plataforma
        m2, s2 = escolher(_search(limpo, so_switch=False))
        if m2 and s2 >= MIN_SCORE_PORTE:
            melhor, melhor_s, porte = m2, s2, True
    out = {"original": raw, "consulta": limpo, "achou": False, "score": round(melhor_s, 2)}
    if melhor and melhor_s >= MIN_SCORE:
        art = (melhor.get("artworks") or melhor.get("screenshots") or [{}])[0].get("image_id")
        capa = (melhor.get("cover") or {}).get("image_id")
        ano = datetime.datetime.fromtimestamp(melhor["first_release_date"], datetime.timezone.utc).year if melhor.get("first_release_date") else None
        out.update(achou=True, porte=porte, nome=melhor["name"], ano=ano,
                   nota=round(melhor["total_rating"] / 10, 1) if melhor.get("total_rating") else None,
                   generos=genres_pt(melhor), sinopse=melhor.get("summary"),
                   capa=_img(capa, "cover_big_2x") if capa else None,
                   banner=_img(art, "1080p") if art else None,
                   popularidade=melhor.get("total_rating_count", 0), lancamento=melhor.get("first_release_date"),
                   similares=[{"nome": x["name"], "capa": _img(x["cover"]["image_id"], "cover_big") if x.get("cover") else None}
                              for x in melhor.get("similar_games", [])][:6])
    cache[chave] = out
    json.dump(cache, open(CACHE, "w"), ensure_ascii=False, indent=1)
    return out


if __name__ == "__main__":
    for titulo in sys.argv[1:]:
        r = lookup(titulo)
        print(json.dumps({k: v for k, v in r.items() if k != "sinopse"}, ensure_ascii=False, indent=1))
