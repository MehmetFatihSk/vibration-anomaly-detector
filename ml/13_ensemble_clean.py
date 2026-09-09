#!/usr/bin/env python3
"""Topluluk degerlendirmesi - SIZINTISIZ.

ONCEKI HATA (ml/12_improve.py):
  Katman k test edilirken toplulukta j != k olan modeller kullanildi.
  Ama model j, folds[j] ve folds[j+1] disinda HER SEYLE egitiliyor -
  yani katman k'nin kayitlarini gormus oluyor. Model kendi egitim
  verisini iyi yeniden urettigi icin yanlis alarm yapay olarak dusuyordu.

DOGRUSU
  Her katman icin topluluk, O KATMANI HIC GORMEYEN modellerden kurulur:
  ayni egitim setiyle, farkli rastgele tohumlarla egitilmis M model.
  Boylece topluluk kazanci varsa gercek, yoksa ortaya cikmaz.
"""
from __future__ import annotations
import sys
from pathlib import Path
import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
from importlib import import_module
tr = import_module("03_train_autoencoder")

ART = Path(__file__).resolve().parent / "artifacts"
K, SEED = 7, 42


def alarm(e, on, need):
    c = 0
    for v in e:
        if v > on:
            c += 1
            if c >= need: return True
        else:
            c = 0
    return False


def crossval(Xs, y, fid, n_models=1, need=2, target_fpr=0.01, bootstrap=False):
    rng = np.random.default_rng(SEED)
    healthy = np.unique(fid[y == 0]); rng.shuffle(healthy)
    folds = np.array_split(healthy, K)
    n = Xs.shape[1]
    dims = [n, n, max(2, n // 2), n, n]

    fp_t = fp_n = 0; det = {1: [], 2: []}
    for k in range(K):
        te_f, va_f = folds[k], folds[(k + 1) % K]
        tr_f = np.concatenate([folds[j] for j in range(K) if j not in (k, (k+1) % K)])
        sel = lambda fs: (y == 0) & np.isin(fid, fs)
        xtr_all = Xs[sel(tr_f)]

        members = []
        for m in range(n_models):
            # Ayni egitim seti, farkli tohum. Istege bagli olarak kayit
            # bazli bootstrap ile cesitlilik artirilir.
            r = np.random.default_rng(SEED + 1000 * k + m)
            if bootstrap and n_models > 1:
                pick = r.choice(tr_f, size=len(tr_f), replace=True)
                xtr = Xs[(y == 0) & np.isin(fid, np.unique(pick))]
            else:
                xtr = xtr_all
            mu, sd = xtr.mean(0), xtr.std(0); sd[sd < 1e-8] = 1.0
            nrm = lambda a, mu=mu, sd=sd: (a - mu) / sd
            p = tr.init_params(dims, r)
            p, _ = tr.adam_train(p, nrm(xtr), nrm(Xs[sel(va_f)]),
                                 tr.EPOCHS, tr.LR, tr.PATIENCE, r)
            members.append((p, nrm))

        err = lambda X: np.mean([tr.recon_error(p, nrm(X)) for p, nrm in members], axis=0)
        on = float(np.quantile(err(Xs[sel(va_f)]), 1 - target_fpr))
        e_all = err(Xs)
        for f in te_f:
            fp_t += alarm(e_all[fid == f], on, need); fp_n += 1
        for c in (1, 2):
            det[c].append(np.mean([alarm(e_all[fid == f], on, need)
                                   for f in np.unique(fid[y == c])]))
    return fp_t / fp_n, np.mean(det[1]), np.mean(det[2])


def main():
    d = np.load(ART / "features.npz")
    X, y, fid = d["X"].astype(np.float64), d["y"], d["file_id"]
    X8 = X[:, 4:]

    print("SIZINTISIZ topluluk: her katmanin modelleri O KATMANI hic gormez\n")
    print(f"{'varyant':38s}{'YANLIS ALARM':>14s}{'imbalance':>12s}{'h-misalign':>12s}")
    print("-" * 76)
    for name, nm, need, fpr, bs in [
        ("A tek model (mevcut)",            1, 2, 0.01,  False),
        ("E 5 model, ayni veri",            5, 2, 0.01,  False),
        ("F 5 model, bootstrap",            5, 2, 0.01,  True),
        ("F 5 model, bootstrap, hedef %0.5",5, 2, 0.005, True),
        ("F 5 model, bootstrap, 3 ardisik", 5, 3, 0.01,  True),
    ]:
        fp, d1, d2 = crossval(X8, y, fid, n_models=nm, need=need,
                              target_fpr=fpr, bootstrap=bs)
        print(f"{name:38s}{fp*100:13.1f}%{d1*100:11.1f}%{d2*100:11.1f}%")


if __name__ == "__main__":
    main()


def multi_seed(Xs, y, fid, n_models, seeds=(42, 7, 2024), need=2, fpr=0.01):
    """Ayni deneyi farkli tohumlarla tekrarlar.

    NEDEN: 49 kayitla egitilen model, rastgele baslangica belirgin sekilde
    duyarli. Tek kosunun sonucunu raporlamak sansli tohumu raporlamak olur.
    """
    global SEED
    out = []
    for s in seeds:
        SEED = s
        out.append(crossval(Xs, y, fid, n_models=n_models, need=need, target_fpr=fpr))
    a = np.array(out)
    return a.mean(axis=0), a.std(axis=0)
