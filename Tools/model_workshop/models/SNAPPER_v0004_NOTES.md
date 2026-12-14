# Snapper: Workshop versions v1 to v4

`snapper_v0004.json` is Matt's latest Snapper from the Model Workshop (version 4).
I rebuilt it by replaying the stored edits on the imported v0, and the replay matches the stored v4 model.
`Content/Models/Snapper.cmvox` and `Content/Models/Snapper.cmmodel.json` were exported from it with
`node Tools/model_workshop/export_model.mjs Tools/model_workshop/models/snapper_v0004.json`.

Part coordinates are in voxels (7 voxel size), with x forward, y right and z up.

## v1: belly strays
Matt: "fix the stray underneath belly parts that separate when he walks"
- The inner half (toward the body centre) of each leg grid was the belly underside, so it swung with the leg.
- Four new parts, BellyFL/FR/BL/BR, are copies of each leg parented to **Shell**, keeping only that inner half. They are static, so they no longer move with the walk.
- The same inner half was cleared from LegFL/FR/BL/BR (LegFL y 12-18, LegFR y 0-4, LegBL y 12-18, LegBR y 0-4).
- The Walk clip was rewritten. Its legs now pitch ±26°, lift up to 8 voxels in z and roll up to 10° on the lifted leg. It also has a ±3° body roll, a head bob and a jaw chew.

## v2: stray voxels on the front-right leg
- Three single voxels were cleared on LegFR at [11,7,5], [6,8,5] and [3,11,5].

## v3: hip joints (viewer only)
- Soft joints Shell to each leg were added at the top of the leg, radius 16. Workshop-only skinning; the .cmvox carries no joints.

## v4: knee split
Matt: "split each leg into parts and add the knee joint"
- Each leg was split at mid height (z 3) into an upper leg (LegXX, z 3-5) and a foot (FootFL/FR/BL/BR, z 0-2).
- Each foot is parented to its leg, with offset [0,0,-3] and pivot z 3, so the knee hinge is the top of the foot.
- New Walk tracks: as a leg lifts, its foot pitches down up to 18°, using `-max(0, ±cos(t*3.3)) * 18` and the same phase as that leg's lift.
- Workshop-only soft knee joints of radius 12 were also added.

## Notes for the game side
- LegBL, LegBR and Tail still have no parent (`-`), as in the original file. FootBL and FootBR are parented to their legs.
- The new parts are BellyFL, BellyFR, BellyBL, BellyBR, FootFL, FootFR, FootBL and FootBR. Any C++ that animates legs by name should also drive the feet: pitch them around their pivot, as described for v4 above.
