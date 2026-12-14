"""Writes small stand-in clips for the v0.8.0 clip triggers (CMTest071 8 and the face pictures).

  python Tools/anim/make_trigger_test_clips.py <outdir>

<outdir>/Hero/<Clip>.cmanim.json and <outdir>/Puppy/<Clip>.cmanim.json. They are test stand-ins only
(simple moves so a test can see which clip is playing), never shipped: point cm.Anim.ExchangeDir at
<outdir> for a test run. The Animation Studio makes the real clips.
"""
import json
import os
import sys

UPPER = ["Torso", "Head", "ArmL", "ForearmL", "HandL", "ArmR", "ForearmR", "HandR"]


def clip(rig, name, dur, loop, tracks, mask=None, blend=0.1, events=None):
    return {"format": "cm-anim", "version": 1, "rig": rig, "name": name, "duration": dur, "loop": loop,
            "moveSpeed": 0, "blendIn": blend, "mask": mask or [], "events": events or [], "tracks": tracks}


def nod(bone, ch, amp, dur):
    return {bone: {ch: [[0, 0], [dur * 0.5, amp, "smooth"], [dur, 0, "smooth"]]}}


def show(parts_on, parts_off, dur):
    t = {}
    for p in parts_on:
        t[p] = {"show": [[0, 1, "step"], [dur, 1, "step"]]}
    for p in parts_off:
        t[p] = {"show": [[0, 0, "step"], [dur, 0, "step"]]}
    return t


def main():
    out = sys.argv[1]
    hero, pup = {}, {}
    # Base once clips: a body bob on the torso, each a different size so a test can tell them apart.
    for i, n in enumerate(["ChestOpenSmall", "ChestOpenSmallSide", "ChestOpenBig", "ChestOpenBigSide", "ChestOpenBigBack",
                           "DoorLocked", "IdleStretch", "IdleYawn", "Cheer", "Fanfare1", "Fanfare2"]):
        hero[n] = clip("Hero", n, 1.0, False, nod("Torso", "pitch", 8 + i, 1.0))
    hero["Talk"] = clip("Hero", "Talk", 1.2, True, nod("Head", "pitch", 6, 1.2))
    hero["Dodge"] = clip("Hero", "Dodge", 0.5, False, {"_root": {"pitch": [[0, 0], [0.5, 360, "smooth"]]}})
    hero["Death"] = clip("Hero", "Death", 1.0, False, {"Torso": {"pitch": [[0, 0], [1.0, 70, "in"]]}})
    for n in ["Wave", "Nod", "HeadShake", "Hurt", "Potion", "Cast"]:
        hero[n] = clip("Hero", n, 0.8, False, nod("ArmR", "pitch", 60, 0.8), mask=UPPER)
    hero["PickUp"] = clip("Hero", "PickUp", 0.6, False, nod("ArmR", "pitch", 30, 0.6), mask=UPPER)
    # A head turn and nod for the face checks (base loop).
    hero["HeadTurn"] = clip("Hero", "HeadTurn", 4.0, True, {"Head": {
        "yaw": [[0, 0], [1, 45, "smooth"], [2, 0, "smooth"], [3, -45, "smooth"], [4, 0, "smooth"]],
        "pitch": [[0, 0], [1, -15, "smooth"], [2, 0, "smooth"], [3, 15, "smooth"], [4, 0, "smooth"]]}})
    # Face clips (face layer).
    face_mask = ["EyeL", "EyeR", "EyeClosedL", "EyeClosedR", "EyeHappyL", "EyeHappyR", "LidL", "LidR", "BrowL", "BrowR",
                 "BlushL", "BlushR", "TearL", "TearR", "MouthNeutral", "MouthSmile", "MouthFrown", "MouthOpen", "MouthTalk",
                 "MouthGrin", "MouthGrit"]
    t = show(["MouthSmile", "EyeHappyL", "EyeHappyR", "BlushL", "BlushR"], ["MouthNeutral", "EyeL", "EyeR"], 1.0)
    t["BrowL"] = {"z": [[0, 0], [1.0, 1.5]]}
    t["BrowR"] = {"z": [[0, 0], [1.0, 1.5]]}
    hero["FaceSmile"] = clip("Hero", "FaceSmile", 1.0, True, t, mask=face_mask)
    t = show(["MouthGrit", "TearL"], ["MouthNeutral"], 1.0)
    t["BrowL"] = {"roll": [[0, 0], [1.0, -20]]}
    t["BrowR"] = {"roll": [[0, 0], [1.0, 20]]}
    hero["FacePain"] = clip("Hero", "FacePain", 0.6, False, t, mask=face_mask)
    hero["FaceTalk"] = clip("Hero", "FaceTalk", 0.4, True, {
        "MouthNeutral": {"show": [[0, 0, "step"], [0.2, 1, "step"], [0.4, 0, "step"]]},
        "MouthTalk": {"show": [[0, 1, "step"], [0.2, 0, "step"], [0.4, 1, "step"]]}}, mask=face_mask)
    hero["FaceDetermined"] = clip("Hero", "FaceDetermined", 1.0, True, show(["MouthGrit"], ["MouthNeutral"], 1.0), mask=face_mask)
    for n in ["HappyHop", "Celebrate", "PlayBow", "TailChase", "Stretch", "Yawn", "Growl", "BarkAlert", "Cower", "Whimper",
              "WatchArrow", "HeadTilt", "Sniff"]:
        pup[n] = clip("Puppy", n, 0.8, False, nod("Head", "roll", 25, 0.8))
    for rig, clips in (("Hero", hero), ("Puppy", pup)):
        d = os.path.join(out, rig)
        os.makedirs(d, exist_ok=True)
        for n, c in clips.items():
            json.dump(c, open(os.path.join(d, n + ".cmanim.json"), "w"), indent=1)
    print(f"wrote {len(hero)} Hero and {len(pup)} Puppy test clips to {out}")


if __name__ == "__main__":
    main()
