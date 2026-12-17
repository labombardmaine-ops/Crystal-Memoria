# Felix rig for the Animation Studio

Source: Model Lab "Felix 3d Voxel Model" v31 (from `Felix 3d Voxel Model.glb`, 1 cm voxels, one part).

1. `python prep_felix.py felix_v31.json felix_solid.npy` turns him to face +x (the import stood about 43° off), fills the hollow shell solid and colours the inside from the nearest skin voxel.
2. `python rig_felix.py felix_solid.npy FelixRig.cmmodel.json 2` cuts him into the puppy's bones (Body, Head, Jaw, Tongue, Eyes, EarL/R, LegFL/FR/BL/BR, Tail) at 2 cm voxels. Legs pivot in a disc round the shoulder/hip so pitching keeps the seam closed; the bandana stays on Body.

The Studio loads `crystal-memoria/model-workshop/library/felix-rig.cmmodel.json` (project files) first, then its bundled copy. Same bone names as the puppy, so the Studio's "Give Felix the puppy's moves" copies puppy clips onto him with hops and steps scaled to his size.
