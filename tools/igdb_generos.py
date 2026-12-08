"""Lista os gêneros oficiais do IGDB e os gêneros reais dos jogos do protótipo (só o campo `genres`)."""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import igdb_lookup as L

r = L._post("https://api.igdb.com/v4/genres", headers=L._headers(), raw=b"fields name,slug; limit 50; sort name asc;")
print(len(r), "gêneros no IGDB:")
print(" | ".join(g["name"] for g in r))
print()
for q, so_switch in [("The Legend of Zelda: Breath of the Wild", True), ("The Legend of Zelda: Ocarina of Time", False),
                     ("The Legend of Heroes: Trails beyond the Horizon", True), ("Fuga: Melodies of Steel 2", True)]:
    c = L._search(q, so_switch=so_switch)
    best = max(c, key=lambda g: L._score(q, g["name"]))
    print(best["name"], "->", [x["name"] for x in best.get("genres", [])])
