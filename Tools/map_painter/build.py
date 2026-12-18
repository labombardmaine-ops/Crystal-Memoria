"""Builds the Map Painter page: painter.html with the current Content/MapData maps embedded.

Run:  python Tools/map_painter/build.py   (writes Tools/map_painter/index.html, git-ignored)
The published page is the claude.ai artifact "Crystal Memoria Map Painter".
"""
import json
import os

D = os.path.dirname(os.path.abspath(__file__))
MAPS = os.path.join(D, "..", "..", "Content", "MapData")
src = open(os.path.join(D, "painter.html"), encoding="utf-8").read()
maps = {k: open(os.path.join(MAPS, k + ".txt"), encoding="utf-8").read() for k in ["Tidewell", "Meadow", "World"]}
js = json.dumps(maps).replace("<", "\\u003c")
open(os.path.join(D, "index.html"), "w", encoding="utf-8").write(src.replace("/*__MAPS__*/", js))
print("wrote", os.path.join(D, "index.html"))
