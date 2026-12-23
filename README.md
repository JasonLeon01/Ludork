# MapML

MapML trains four independent conditional generators for Magic Tower maps. A model works on one grid size and one style. It predicts terrain, objects and relative strength. A separate step matches those predictions to concrete monsters and items from a reference game.

## Windows setup

Run the commands below in PowerShell from the MapML worktree. The training environment targets Python 3.12 and an NVIDIA GPU with a driver that supports the CUDA 12.8 PyTorch wheel. Skip environment creation if the project already has a virtual environment.

```powershell
py -3.12 -m venv .venv
$py = ".\.venv\Scripts\python.exe"
& $py -m pip install -r requirements-train.txt
& $py -m pip check
& $py -c "import torch; assert torch.cuda.is_available(); print(torch.__version__, torch.cuda.get_device_name())"
```

For extraction alone, install `requirements.txt`. Use `extract.py INPUT MapDataset` on unpacked projects. Extraction uses independent JSON files and PNG previews. Training reads the JSON files. Keep the source artwork for generating previews. The scripts do not execute the downloaded game scripts.

## Dataset screening

Use a fresh output directory when rebuilding a dataset. Re-extract before training to include the terrain grid and screening decisions. Old files in a reused output directory are not automatically removed. Use distinct work names across sources to avoid combining projects that share a name.

For expanded RPG Maker XP and VX projects, the extractor recognizes a project marker or a matching set of MapInfos, System and numbered map files in Data. It reads the compressed script slot even when the authoring tool appended source caches. It does not open ZIPs or RGSS archives. For H5 games, extract the downloaded ZIPs first. Each invocation of `download_h5.py` fetches at most 100 new works and skips existing ZIPs and directories.

XP passage and priority tables, VX passage flags and H5 map definitions determine terrain. A star tile can act as a wall. Unknown terrain is not empty space. A completely blocked, unused outer ring of a 13×13 RPG Maker board can be cropped to its 11×11 interior. A transfer just outside a board can mark the adjacent free edge cell. A transfer behind an event retains its link and the event keeps its label. Some shared stair events choose their destination while the game is running. Explicitly named up and down transfers can still establish a regular floor. Dynamic scripts are not executed.

Screen each work after resolving connections and before writing training groups. Use one vote per candidate map ID, including maps with both styles. Story, supply, templates, unknown maps and maps with no confirmed pickups are outside the denominator. Maps with no pickups go under `no_items/<size>/<work>/`. The report distinguishes floors without pickup events from floors whose events could not be assigned a pickup label. A conditional event name or sprite alone does not prove that an item is available. A known pickup type still counts when its strength is unknown. A majority of unresolved terrain cells makes the layout unknown. The layout checks are heuristics.

- **Crowded** uses local concentrations in 3×3, 4×4 and 5×5 windows, adjacency and whole-map density. A walled cluster of rewards behind a door can be protected from this count.
- **Empty** covers both large blank areas and long uninterrupted runs of empty ground. The area threshold is 20% of the board in fully open or void 3×3 windows or solid unused 4×4 regions. Also flag a straight empty run of at least seven cells, four or more completely empty 2×2 windows, or a run of six cells together with at least two such windows. Windows may overlap. Events, walls and unknown cells interrupt a run. Blocking tiles remain impassable.

Dirty floors go to `dirty/<size>/<work>/` with one or both reasons. When **more than 40%** of the candidate floors are dirty, put the remaining training categories of the work under `excluded/`. At exactly 40% keep its clean floors. `reports/<work>.json` lists the denominator, dirty count, decision and per-floor measurements. No training group reads the excluded, dirty or report directories.

## Training

To guide all groups with an existing work, set the shell variable `MAPML_STYLE_WORK` to its extracted directory name. Use the exact name from the dataset, including any source prefix. Omit `--style-work` to learn the density distribution of each group independently.

```powershell
& $py train.py --prepare-only --style-work $env:MAPML_STYLE_WORK
& $py train.py --group all --seed 1729 --style-work $env:MAPML_STYLE_WORK
```

Choose one of `regular_11`, `regular_13`, `bigmap_11`, `bigmap_13` instead of `all` to train only that group. Each run starts with fresh parameters. Use `--runs` to select a different output directory for experiments. Reusing a run directory replaces its split and training outputs. `--data` selects the input root. The optional `--batch` and `--epochs` arguments override the per-group defaults.

### Data contract

Each group reads the corresponding `MapDataset/<style>/<size>/<work>/` directories. Sort the work directory names by Unicode code point. Move the selected style work to the training end of this order. The first `floor(work_count / 10)` whole works form the validation set. Everything else in that group is training data. At least ten works are needed. No map from the same work enters both sets within a group. Exclude story, supply, unknown, dirty, unconfirmed and item-free floors, plus all floors of rejected works. A dual-labelled map is processed independently in each group.

- Regular maps retain stairs and treat horizontal transfers as open ground. Big maps retain transfer locations and treat stairs as open ground.
- The three planes of `grids.npy` store the semantic label, ordinary enemy rank and pickup rank. See `mapml/labels.py`. Coordinates are zero-based `(x, y)` from the top left. Arrays use `[y, x]`.
- Estimate ordinary strength within each map by ranking distinct attack, defence and HP values with weights 2, 2 and 1. Exclude temporary blockers from this ranking. The five ordinary tiers are relative. Static training labels cannot prove a battle outcome.
- Group items by effect within each work. Rank distinct static gains, applying the floor ratio when the effect uses it. Attack and defence have up to three tiers each, healing up to four. An unknown tier has value `-1` and contributes no tier loss. This preserves known item categories even when a script is dynamic.
- Project files are read concurrently using the available logical processors and merged in directory order. Definitions are parsed once per work in a group. Matrices stay on the GPU throughout training.

### Model and evaluation

| Group | Residual blocks | Channels | Candidate batches | Epoch limit |
|---|---:|---:|---|---:|
| regular_11 | 6 | 64 | 64, 128, 256 | 180 |
| regular_13 | 6 | 64 | 64, 128, 256 | 180 |
| bigmap_11 | 4 | 32 | 16, 32 | 240 |
| bigmap_13 | 6 | 64 | 32, 64, 128 | 180 |

The network keeps full spatial resolution. The smaller model uses a dilated middle block. Before training, warm up and time each batch size. Pick the smallest batch within 7% of peak throughput, then reset the model and optimizer. Training uses BF16 mixed precision when supported, AdamW, a peak learning rate of 0.0003, 5% warmup and cosine decay. Rotations and reflections transform all planes together, only during training.

The network learns seven conditions from each training grid. These are wall and perimeter wall fractions, the fraction of junction cells, vacancy in rooms and corridors, and the proportions of items and enemies. A room cell has at least three walkable neighbours. Other walkable cells count as corridors. Vacancy excludes fixed exits and unknown labels. Validation uses a fixed central profile. Sampling varies the paired conditions across candidates.

The optional style work supplies aggregate statistics from distinct, accepted full-size boards with at least 95% known labels. Pool ratios across sizes and exit types so a work with few large layouts can guide all four groups. For each model, sample its own training floors with replacement, favouring well-labelled floors close to the reference. All training floors remain in the copy check. The reference profile stores medians and spread, with vacancy, longest empty lines, 2×2 windows, empty dead ends and distance from events included in the fit score. No reference grid is pasted into an output. If a selected work has no suitable floors, preparation fails.

At least one third of the perimeter must be known non-wall cells, excluding all stair and portal anchors. At least three sides must each contain three such cells outside the corners. This requires at least 16 usable edge cells on a 13×13 map and 14 on an 11×11 map. Merely cutting exits through a wall does not qualify.

Condition on locked positions and the blocker flag. Mask whole layouts, random cells or the contents of known ground. Compute cross-entropy only on hidden, labelled cells. The terrain and content losses each have weight 1. The two rank losses each have weight 0.5. Validation uses fixed masks, averages losses within each work and then gives each work equal weight.

Every five epochs and at the final epoch, evaluate 64 fixed conditions and seeds. Record the fractions satisfying the rules and passing the duplicate check. The comparison includes rotations and reflections, excluding unknown and locked cells. Zero differences count as an exact copy. A nonzero difference of at most 5% counts as a near copy. Compare layout statistics with the training set, including wall density, transitions, resource counts and route lengths.

| Selection metric | Standard groups | bigmap_11 |
|---|---:|---:|
| Passing fraction | 35% | 45% |
| Layout distribution | 25% | 25% |
| Diversity among passing maps | 10% | 10% |
| Distance to closest training layout | 10% | 10% |
| exp(−validation loss) | 20% | 10% |

With a style work, the table contributes 65% of the checkpoint score and mean reference fit contributes 35%. The same layout filters apply in validation and generation. A checkpoint must produce a passing map to be eligible. Stop after ten consecutive evaluations without improvement once an eligible checkpoint exists and at least 80 epochs have run, or at the configured epoch limit. Reload the best model and check it on fresh seeds. For small validation sets, report two-exit generation checks separately and avoid inferring generalization from validation loss alone.

### Run files

Keep each `Runs/<group>/` directory together. Generation needs the split and encoded grids to compare candidates against training data.

| File | Purpose |
|---|---|
| `split.json` | Work lists, ordered records and label coverage |
| `grids.npy` | Encoded maps in record order |
| `config.json` | Actual network size, batch timings, precision, GPU and seed |
| `history.jsonl` | Per-epoch losses and evaluation metrics |
| `best.pt`, `last.pt` | Selected and final inference weights |
| `result.json` | Selection, duration, peak tensor memory and fresh-seed check |
| `audit.json` | A second fixed set of 64 conditions, excluded from checkpoint ranking |

## Generate a floor

Set `MAPML_PROJECT` in your shell to the unpacked H5 project directory containing the reference sprites and data files. Supply this directory to `--project` for every generation command. The project supplies artwork and item effects independently of the style work used in training.

For macOS inference, use a Python 3.12 environment with the extraction dependencies, NumPy and the standard PyTorch wheel.

~~~sh
python3.12 -m venv .venv
.venv/bin/python -m pip install -r requirements.txt 'numpy>=2,<3' 'torch==2.11.0'
.venv/bin/python generate.py --group regular_11 --seed 1112 --project "$MAPML_PROJECT"
~~~

Keep each group's `best.pt`, `split.json` and `grids.npy` together under `Runs/<group>/`. Weights are saved on CPU. Inference uses CUDA when available and otherwise runs on CPU, including on macOS. Training requires CUDA. Supply the unpacked reference project's data and sprites with `--project`. Generation rejects crowded and empty layouts before ranking the remaining candidates.

```powershell
& $py generate.py --project $env:MAPML_PROJECT --group regular_11 --seed 1112 --down 1,9
& $py generate.py --project $env:MAPML_PROJECT --group regular_13 --seed 1302 --up 0,1 12,1 --down 6,12 --blocker skeletonWarrior
& $py generate.py --project $env:MAPML_PROJECT --group bigmap_11 --seed 1124
& $py generate.py --project $env:MAPML_PROJECT --group bigmap_13 --seed 1307 --portals 0,6 12,6 --blocker
```

- Use `--weights best` (default) or `--weights last`. Select `--runs` and `--output` to change the checkpoint and output roots. Each group writes its own files.
- For regular floors, supply one or more coordinates after either `--up` or `--down`. An omitted direction gets exactly one random staircase. With neither option, one of each is generated.
- For big maps, use `--portals` to reserve specific points, or omit it for two random positions on distinct sides. All reserved positions appear as plain ground in the clean image. Duplicate or out-of-bounds positions are rejected.
- Omit `--blocker` to disable unbeatable monsters. Pass the flag alone to choose an eligible monster, or add its ID. The model chooses the location. Use `--seed` to repeat the sampling conditions, `--candidates` to change the search budget and `--temperature` to vary sampling. Reproduction can depend on GPU, library version and batch size.
- `--enemies` accepts the minimal ID-keyed JSON in [examples/enemies.json](examples/enemies.json). `--reference` takes [examples/reference.json](examples/reference.json). The default player has 1,000 HP, 10 attack and 10 defence. The roster uses ordinary enemies from the opening combat floors MT2–5 of 雷霆缉毒.
- The reference uses player-first attacks. An enemy is a blocker if the player cannot penetrate its defence or total counter damage is at least current HP. Otherwise, counter damage is `((maxhp - 1) // (player.atk - enemy.pdef)) * max(0, enemy.atk - player.pdef)`. Empty strength tiers reuse the nearest available ordinary tier. The reference does not model specials.

Check four-way connectivity twice. Every non-wall cell must belong to the same connected component with monsters and doors traversable. With the blocker impassable, a regular map must retain at least one down-to-up route. A big map must retain mutual access between all portals. For a pair of aligned portals on opposite sides, reject an uninterrupted straight crossing. Prefer routes with turns and worthwhile side branches. Except on multi-stair maps, a blocker must guard an optional reward. These checks do not simulate cumulative combat damage or a complete playthrough.

Sampling fills terrain over 16 passes and contents over 12. The example palette supports yellow, blue and red doors and keys, attack and defence gems, and healing items. Equipment and other rewards can be learned but are outside this generation palette. To place a blocker, rank locations by the model's blocker logits with sampling noise. Decode one eligible guard slot on a floor or ordinary monster cell. A layout without a legal slot fails the request. No corridors are carved after sampling.

During content sampling, the model adjusts vacancy separately in rooms and corridors. Door predictions set a budget. The decoder resamples those positions from non-door content before choosing legal gates, so unused proposals retain model-generated contents. The model ranks gate positions and colours, and the decoder only accepts straight, one-cell openings with solid flanks. The edge of the map also acts as a solid flank. Closing any one door with the others open must cut off a reward from **all** entrances. No gated branch may contain a second door. With all doors and the blocker closed, the accessible region from the down stairs or portals must contain enough keys of each colour. At least one legal door is required.

The generator draws 256 candidates by default. Among valid, original layouts it uses a blend of layout fit and distance to training maps (65%) plus gated branches, content variety, perimeter use and portal detours (35%). With a reference profile this blend contributes 30% of the rank and reference fit contributes 70%. Candidate ranking gives extra weight to room and corridor vacancy, long empty stretches and door density. Checkpoint comparisons still give all reference features equal weight. It fails explicitly if no candidate passes. Rerun with more candidates or different settings.

Each selected map writes `Generated/<group>.json`, `<group>.png` and `<group>_annotated.png`. Read the JSON legend with its space-separated rows. It records the concrete IDs, damage or effects, entrances, sampling parameters and checkpoint. The annotations show enemy strength, item tiers, reserved portals and temporary blockers.
