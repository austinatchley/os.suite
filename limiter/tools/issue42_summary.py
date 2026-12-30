"""Summarise the issue #42 sweep: osl_bench grid runs of grids/issue42.json at several --over and --character.

    python tools/issue42_summary.py OUT_DIR

OUT_DIR holds one osl_bench output folder per run, named o<over>_c<character> (for example o7_c0.3), each with
results_grid.csv. Prints one markdown table per drive and Character: each smoother against the default cascade,
on mixes (synthetic and real) and on every signal for the distortion probes.
"""
import glob
import os
import re
import sys

import pandas as pd

BASE = "smo=cascade(order=3)"


def load(folder):
    frames = []
    for path in sorted(glob.glob(os.path.join(folder, "o*_c*", "results_grid.csv"))):
        over, character = re.search(r"o([\d.]+)_c([\d.]+)", path).groups()
        frame = pd.read_csv(path)
        frame["over"] = float(over)
        frame["character"] = float(character)
        frame["combo"] = frame["combo"].str.replace(r" @c\d+$", "", regex=True)
        frames.append(frame)
    return pd.concat(frames, ignore_index=True)


def summary(results):
    mixes = results[results["signal"].str.startswith("mix") | (results["kind"] == "mix")]
    musical = results[~results["signal"].str.startswith("probe")]
    by = ["over", "character", "combo"]
    table = mixes.groupby(by).agg(tp_gr_max=("tp_gr_max", "mean"), tp_gr_worst=("tp_gr_max", "max"),
                                  tp_share=("tp_share", "mean"), lag_max=("lag_max", "mean"))
    table = table.join(musical.groupby(by).agg(drive=("drive_db", "mean"), punch=("punch", "mean"),
                                               gmod_lf=("gmod_lf", "mean"), gmod_hf=("gmod_hf", "mean"),
                                               tp_worst=("tp_out", "max")))
    probes = results[results["signal"].str.startswith("probe")]
    for column in ("sub_h3", "sub_imd", "smpte_imd"):
        if column in probes:
            table = table.join(probes.groupby(by)[column].max())
    return table.reset_index()


def main():
    table = summary(load(sys.argv[1]))
    pd.set_option("display.width", 250)
    for (over, character), group in table.groupby(["over", "character"]):
        base = group[group["combo"] == BASE].iloc[0]
        group = group.copy()
        group["drive"] -= base["drive"]
        print(f"\n### {over:g} dB over, Character {character * 100:g}\n")
        shown = group.drop(columns=["over", "character"])
        print("| " + " | ".join(shown.columns) + " |")
        print("|" + "---|" * len(shown.columns))
        for row in shown.itertuples(index=False):
            print("| " + " | ".join(v if isinstance(v, str) else f"{v:.2f}" for v in row) + " |")


if __name__ == "__main__":
    main()
