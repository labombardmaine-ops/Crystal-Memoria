# Props from the Asset Extractor

`source/` holds the models exactly as the Asset Extractor made them (cm-model JSON).
`node Tools/props/bake_props.js` writes `Content/Models/Props/<name>.cmmodel.json`: the same model
plus `bounds` (cm), `deckTop` for structures and `baked` keyframes for each animation clip, because
the game can't evaluate the Extractor's formulas. `model-core.js` is the Model Lab's model library.

In the game, `ACMModelProp` (Source/CrystalMemoria/World/CMModelProp.*) loads a file by name and the
map's `[props]` lines place them, e.g. `Model 8 42 31 46 name=rock1 count=3 yaw=random scale=0.8-1.2`.
Every key is listed above `ACMArea::SpawnModelProps` in CMArea.cpp.

| Model | Kind | Voxel | Size | Collision | Animation |
|---|---|---|---|---|---|
| rock1 | prop | 3 cm | 1.2 × 1.0 × 0.7 m | box | none |
| rock_bundle1 | prop | 3 cm | 1.4 × 1.3 × 0.9 m | box | none |
| bush1 | plant | 12.5 cm | 1.7 × 1.55 × 0.9 m (rebuilt, Felix batch) | none | Sway |
| flowers1 | plant | 3 cm | 0.45 × 0.45 × 0.5 m | none | Sway 2.5 s |
| single_grass_blade1 | plant | 12.5 cm | 1 m tall | none | Sway 2.5 s |
| single_grass_blade_high | plant | 3 cm | 0.75 m tall | none | Sway 2.5 s |
| brown_cat_tail | plant | 3 cm | 1.5 m tall | none | Sway 2.5 s |
| lilypad_small | plant | 12.5 cm | 0.75 m across | none | Sway 2.8 s (bob) |
| lilypad_large | plant | 3 cm | 1.1 m across | none | Sway 2.5 s (bob) |
| bridge_wooden_4_post | structure | 3 cm | 4 × 2 × 2.25 m | voxels | none |
| sword_emerald | prop | 1 cm | 1.23 × 0.35 × 0.08 m, lying flat | none | none |
