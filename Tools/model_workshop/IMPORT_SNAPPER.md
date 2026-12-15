# Bringing a new Behemoth Snapper into the game (one step)

    node Tools/model_workshop/export_model.mjs <path-to>/behemoth-snapper.cmmodel.json --name BehemothSnapper

This writes Content/Models/BehemothSnapper.cmmodel.json and BehemothSnapper.cmvox; the game reads the
.cmvox when the Snapper spawns. No code change is needed as long as the part names stay the same
(Body, HipXX/KneeXX/FootXX, ClawXXn, Tail1-5, Neck1-4, Head, Jaw, Tongue, ShellCrystals).
If a needed part is missing the game logs it and falls back to the classic body (Snapper.cmvox,
kept in the repo). cm.Snapper.Model 0 also picks the classic body.

model-core.js here is the Model Lab's copy with one fix: toCmvox pushed every voxel line with
`lines.push(...vox)`, which overflows the call stack for a part this big (the Body has ~249k voxels).
