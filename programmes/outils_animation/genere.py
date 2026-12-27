"""Prepare l'animation de demarrage : images.cpp la dessine, ce script la compresse dans anim.c.
   Usage : python3 genere.py ../chrony_ecran/anim.c      (g++, gcc, et les modules numpy et lz4)"""
import os, subprocess, sys, tempfile
import numpy as np, lz4.block
ici = os.path.dirname(os.path.abspath(__file__)); t = tempfile.mkdtemp(); f = lambda n: os.path.join(ici, n)
subprocess.check_call(["gcc", "-O2", "-c", f("logo.c"), "-o", t + "/logo.o"]); subprocess.check_call(["g++", "-O2", "-w", f("images.cpp"), f("dessin.cpp"), t + "/logo.o", "-o", t + "/images"])
im = np.frombuffer(subprocess.check_output([t + "/images"]), "<u2").reshape(-1, 600, 1024)
petite = im[:, ::2, ::2]; tirs = [l for l in open(f("logo.c")) if l.startswith("{") and "}" in l][-1]
fin = int(tirs.rstrip().rstrip(",}").split("{")[-1].split(",")[0]) + 230 + 370 + 10    # fin des billes, comme dans dessin.cpp
nb = next(i for i in range(len(im)) if i * 1000 // 24 > fin)                          # l'allumage est calcule par la carte
avant = np.zeros((300, 512), "<u2"); brut = b""
for i in range(nb):                                                                  # par image : 1 bit par groupe de 8 points, puis les groupes changes
    d = (petite[i] != avant).reshape(300, 64, 8).any(2)
    brut += np.packbits(d, bitorder="little").tobytes() + petite[i].reshape(300, 64, 8)[d].tobytes(); avant = petite[i]
net = im[-1].tobytes(); lz = lambda x: lz4.block.compress(x, mode="high_compression", compression=12, store_size=False)
B, N = lz(brut), lz(net)
def mots(nom, x):
    v = np.frombuffer(x + bytes(-len(x) % 4), "<u4"); return f"const uint32_t {nom}[]={{\n" + "".join(",".join(map(str, v[i:i + 16])) + ",\n" for i in range(0, len(v), 16)) + "};\n"
with open(sys.argv[1], "w") as s:
    s.write("// Fichier produit par outils_animation/genere.py, ne pas modifier\n#include <stdint.h>\n" + mots("anim_billes", B) + mots("anim_net", N))
    s.write(f"const uint32_t anim_images={nb},anim_billes_taille={len(B)},anim_billes_brut={len(brut)},anim_net_taille={len(N)};\n")
print(nb, "images,", len(B), "octets pour les billes,", len(brut), "une fois ouvertes,", len(N), "octets pour le logo net")
