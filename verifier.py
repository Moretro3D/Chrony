"""Verifie que la page et les programmes vont ensemble avant la mise en ligne."""
import json, sys
page = open("web/index.html", encoding="utf-8").read()
for n in ("ecran", "radar"):
    m = json.load(open(f"web/{n}.json", encoding="utf-8"))
    assert f'{n}.json?v={m["version"]}' in page, f"{n} : version differente dans la page"
    parts = m["builds"][0]["parts"]
    assert [p["offset"] for p in parts] == [0, 0x8000, 0xE000, 0x10000], f"{n} : adresses"
    fin = 0
    for p in parts:
        d = open("web/" + p["path"], "rb").read()
        assert p["offset"] >= fin and len(d) > 1000, p["path"]
        if p["path"].endswith(("-boot.bin", "-app.bin")): assert d[0] == 0xE9, p["path"]
        fin = p["offset"] + len(d)
    assert not (0x9000 < parts[1]["offset"] + 3072), "la memoire des reglages serait effacee"
    if n == "ecran": assert ("Chrony ecran " + m["version"]).encode() in open("web/" + parts[3]["path"], "rb").read(), "programme d'une autre version"
print("Tout est en ordre.")
