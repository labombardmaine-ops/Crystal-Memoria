# v0.7.8 release checklist

Nothing here is done without Matt's own go for the release itself.

1. **Adopt every Studio clip into Content.** Shipping never reads the exchange folder
   (`F:\Crystal Memoria Claude\anim`). In the editor build run `CMAnimAdopt Hero` and `CMAnimAdopt Puppy`
   (all clips), then `git status Content/Anim` and record the number of clips adopted (new and changed)
   in the release report. This includes the stronger BangsSway (Dec 15).
2. **Matt's refined Snapper.** Import with `node Tools/model_workshop/export_model.mjs <file> --name BehemothSnapper`
   (add `--chunk <piece>` for each piece if the Lab stored it as gzipped chunks). Check whether the Lab's
   export already carries the joint plugs (`jointPlugs: true` in the .cmmodel.json); if not, run
   close_joints on it (see IMPORT_SNAPPER.md) and re-export. Then run the joint-gap check
   (Tools/model_workshop/joint_gaps.mjs) and test 27; report the body build time (flag it past ~400 ms packaged).
3. Tests: 7 (boss), 11 (wheel), 12 (fight cover), 14 and 25 (naps), 23 (Snapper, see-through), 26 (bangs), 27 (Snapper joints).
4. Package the Shipping build, run it, and only then tag and release, with Matt's go.
