# ARDY → hero clips

[NVIDIA ARDY](https://github.com/nv-tlabs/ardy) generates human motion from a text prompt ("a person
jumps over a puddle"). `ardy_to_cmanim.py` retargets that motion onto the hero's part rig and writes
an ordinary `cm-anim v1` clip into `Content/Anim/Hero/`. A running development build hot-reloads it,
and you polish it in the Animation Studio like any other clip.

ARDY only makes realistic adult motion. Treat its output as a first pass: the hero is chibi, so most
clips want exaggeration, snappier timing and some hand-keyed poses on top.

## 1. Set up ARDY (once, on Windows with an RTX 5070 Ti 16 GB)

ARDY is tested on Linux, so it runs under WSL2. The game and the Studio stay on Windows.

1. **WSL2 + Ubuntu.** In an admin PowerShell: `wsl --install -d Ubuntu-22.04`, then reboot. Keep the
   normal Windows NVIDIA driver up to date. Don't install a Linux driver inside WSL; `nvidia-smi`
   inside Ubuntu should already list the 5070 Ti.
2. **Give WSL enough memory.** The text encoder is an 8B language model. On 16 GB of VRAM it's best
   run on the CPU (see step 6), which needs about 20 GB of system RAM. Create
   `C:\Users\<you>\.wslconfig` with:
   ```
   [wsl2]
   memory=24GB
   ```
   then run `wsl --shutdown`. Use less if the PC has less RAM. Prompts just encode slower.
3. **Build tools and Python** (inside Ubuntu):
   ```bash
   sudo apt update && sudo apt install -y git cmake build-essential python3.11 python3.11-venv
   git clone https://github.com/nv-tlabs/ardy && cd ardy
   python3.11 -m venv .venv && source .venv/bin/activate
   ```
4. **PyTorch for Blackwell.** RTX 50-series cards need a CUDA 12.8 or newer PyTorch build. Older
   wheels fail with "no kernel image is available":
   ```bash
   pip install torch --index-url https://download.pytorch.org/whl/cu128
   pip install -e ".[demo]"
   ```
   (`.[all]` also adds TensorRT for faster generation. It's optional for making clips offline.)
5. **Hugging Face access.** The text encoder is built on Meta Llama 3 8B Instruct, which is gated.
   Request access on its Hugging Face page, make a read token, then run `pip install -U huggingface_hub && hf auth login`.
6. **Start the text encoder on the CPU** in its own terminal and leave it running. This keeps the
   GPU free for the motion model:
   ```bash
   python scripts/run_text_encoder_server.py --device cpu
   ```

## 2. Make a clip

Inside Ubuntu, in the `ardy` folder (second terminal):

```bash
python scripts/generate.py "A person stumbles, windmills their arms and catches their balance." \
    --model core --duration 3 --seed 1 --output stumble
```

That writes `outputs/stumble.npz`. To look at it first, run `python scripts/visualize.py outputs/stumble.npz`
and open http://localhost:2334 in Windows. Try a few `--seed` values or `--num_samples 4` and pick the best one.

Then convert it. Windows drives show up under `/mnt/` in WSL, so point it at the game repo:

```bash
python /mnt/f/<path-to-repo>/Tools/ardy/ardy_to_cmanim.py outputs/stumble.npz --name Stumble --preview stumble.png
```

Options:

| Flag | What it does |
|---|---|
| `--name Stumble` | Clip name and file name (`Content/Anim/Hero/Stumble.cmanim.json`). |
| `--loop` | Looping clip (walks, idles). Made in place: the travel becomes `moveSpeed`, and the turn is removed. Generate a little extra and trim it to a clean cycle first, since ARDY clips don't loop by themselves. |
| `--root-motion` | Keep the travel in `_root` even for a loop. |
| `--in-place` | Drop the travel even for a once clip. |
| `--out path` | Write somewhere else (for example the Studio's import folder). |
| `--preview file.png` | Contact sheet of the retargeted hero (side and front), to check it without opening the game. |

Once clips (no `--loop`) keep ARDY's travel and turn in `_root`. The game turns that into real
root motion, so a "steps back and turns around" clip moves him for real.

Both the **Core** (`--model core`, 20 fps) and **SOMA** (`--model soma`, 30 fps) models work. The
G1 robot model doesn't.

## 3. What the converter does

- **Limbs and torso are aimed, not copied.** Each hero part is pointed along the matching ARDY
  bone: ArmL ← LeftArm→LeftForeArm, ShinL ← LeftLeg→LeftFoot, Torso ← Hips→Neck, and so on. Twist
  comes from the elbow or knee bend, and from the thumb for hands. The two skeletons' rest poses
  and proportions never have to match, so the hero's hanging arms are fine against ARDY's skeleton.
- **The head** uses ARDY's own neck+head rotation relative to the chest, because the Core skeleton
  has no face joints to aim with.
- **_root** gets the hips' travel, scaled by the hero's leg length over ARDY's. It also gets the
  hip-height change (crouches, jumps) and the facing turn (`yaw`).
- **Feet** are calibrated so ARDY's planted foot comes out flat on the hero. `FootL` and `FootR`
  events come from ARDY's foot contacts.
- **Keys** are thinned to the fewest that stay within 0.75° (0.3 cm for root moves) of ARDY's frames.
- Hair, hem, bangs, gear and the face aren't touched. The game's own secondary motion and face
  clips keep running.
- The clip records the prompt in `source.prompt`, so you can regenerate it later.

## Tests

```bash
python Tools/ardy/test_ardy_to_cmanim.py
```

These need no GPU and no ARDY install. The test builds synthetic Core-skeleton poses with known
answers: an arm forward or out to the side, elbow and knee bends, a forward lean, a head nod and a
head turn, a quarter turn, and a walk. It runs them in both world handednesses and checks the
clip's angles against the clip player's conventions. It also checks that every limb, rebuilt by
forward kinematics from the clip, points within 2° of the source bone.
