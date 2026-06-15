# cld-timing

FCC-ee CLD full-sim chain with hit-time information for timing-based vertexing studies.

Covers the complete pipeline: **simulation → digitisation/reconstruction → analysis ntuple**.

---

## Overview

The default CLDConfig reconstruction does not enable time smearing in the
tracker digitisation.  This repository adds timing by configuring
`DDPlanarDigiProcessor`'s built-in `ResolutionT` and
`CorrectTimesForPropagation` parameters, then extracts the resulting hit times
into ROOT TTrees via a Gaudi algorithm (`TrackTimingNtupler`).

The ntupler propagates the last tracker hit time back to the interaction point
using helix geometry, producing per-track `t0` estimates that can be used for
time-of-flight particle identification or timing-based primary-vertex
reconstruction.

> **Known workarounds:**  Several bugs in the key4hep 2026-06-15 stack and
> CLDConfig required non-trivial patches.  Every fix is described in detail in
> [`FIXES.md`](FIXES.md).

---

## Full setup walkthrough

### 0. Prerequisites

All steps require **lxplus** (or any Linux machine with CVMFS access).  Open a
fresh shell for each of the three stages (sim, reco, analysis) or source the
environment once and keep the same shell throughout.

```bash
ssh <username>@lxplus.cern.ch
source /cvmfs/sw-nightlies.hsf.org/key4hep/setup.sh
```

This provides: Gaudi, k4FWCore, EDM4HEP, DD4hep, ddsim, ROOT, and sets
`$K4GEO`.  To reproduce a specific nightly date, use:

```bash
source /cvmfs/sw-nightlies.hsf.org/key4hep/setup.sh -r 2026-06-15
```

### 1. Clone this repository

```bash
git clone https://github.com/<org>/cld-timing.git
cd cld-timing
export REPO=$PWD
```

### 2. Clone CLDConfig

CLDConfig provides the full CLD reconstruction chain (ConformalTracking,
KalmanFitter, PandoraPFA).  It must be cloned inside the `cld-timing`
repository root so that `python/reco/reco_steering.py` can find it at
`$REPO/CLDConfig/CLDConfig/`.

```bash
cd $REPO
git clone https://github.com/key4hep/CLDConfig.git
```

### 3. Download the generator-level sample

The FCC-ee H→μμ sample at √s = 240 GeV used for testing (MIT2024 tutorial):

```bash
cd $REPO
wget https://fccsw.web.cern.ch/fccsw/tutorials/MIT2024/wzp6_ee_mumuH_ecm240_GEN.stdhep.gz
gunzip wzp6_ee_mumuH_ecm240_GEN.stdhep.gz
```

The uncompressed file is ~1 MB and contains several hundred events.

### 4. Build the Gaudi plugin

Source the key4hep stack first if you have not done so already.

```bash
source /cvmfs/sw-nightlies.hsf.org/key4hep/setup.sh
cd $REPO

mkdir build install
cd build
cmake .. -DCMAKE_INSTALL_PREFIX=../install
make install -j4
cd ..
```

Set the environment so that Gaudi can find the plugin at runtime:

```bash
export LD_LIBRARY_PATH=$REPO/install/lib:$LD_LIBRARY_PATH
export PYTHONPATH=$REPO/install/python:$PYTHONPATH
```

The build produces:
- `install/lib/libCLDTimingPlugin.so` — the Gaudi component library
- `install/python/cld-timing/CLDTimingPluginConf.py` — auto-generated
  Python configurables for `TrackTimingNtupler`

`PYTHONPATH` must include `install/python` so that
`from Configurables import TrackTimingNtupler` resolves correctly.
See [Fix 10](FIXES.md#fix-10--tracktimingntupler-configurable-not-found-without-pythonpath).

---

## Step-by-step workflow

### Step 1 — Simulation

Runs Geant4 on the generator-level sample using the CLD o2\_v07 geometry.
`Geant4TrackerWeightedAction` stores the energy-weighted average time of all
Geant4 sub-steps within a sensitive volume as `SimTrackerHit::time`.  This is
the physically correct hit time before any detector-resolution smearing.

```bash
cd $REPO
ddsim --steeringFile python/sim/ddsim_steering.py --numberOfEvents 100
```

Output: `wzp6_ee_mumuH_ecm240_CLD_SIM.root` (~6 s/event, ~90 s geometry
loading)

**Workarounds applied in `python/sim/ddsim_steering.py`:**

| Fix | Description |
|-----|-------------|
| [Fix 1](FIXES.md#fix-1--ddsim-does-not-expand-shell-variables-in-simcompactfile) | `os.path.expandvars()` for `$K4GEO` in `SIM.compactFile` |
| [Fix 2](FIXES.md#fix-2--cppyy-python-313-regression-dict--stdmap-auto-conversion-removed) | Monkey-patch `OutputConfig._configureEDM4HEP` to skip `RunHeader` assignment (cppyy regression) |

### Step 2 — Reconstruction with timing

Runs the full CLD reconstruction chain (ConformalTracking, KalmanFitter,
PandoraPFA) with the tracker digitisers overridden to enable time smearing.
The six `DDPlanarDigiProcessor` instances in `python/reco/TrackingDigi_withTiming.py`
replace CLDConfig's defaults by adding:

- `ResolutionT` — Gaussian smearing of the hit time in nanoseconds
- `UseTimeWindow` — rejection of hits outside a ±3σ time window
- `CorrectTimesForPropagation` — subtracts the light-travel time from the IP

Input/output paths **must be absolute** (see [Fix 4](FIXES.md#fix-4--cldconfigs-pandorapfa-requires-cwd--cldconfigcldconfig)).

```bash
cd $REPO
k4run python/reco/reco_steering.py \
      --inputFiles $REPO/wzp6_ee_mumuH_ecm240_CLD_SIM.root \
      --outputBasename $REPO/wzp6_ee_mumuH_ecm240_CLD \
      --num-events -1
```

Output: `wzp6_ee_mumuH_ecm240_CLD_REC.edm4hep.root`

Verify that the expected collections are present:

```bash
podio-dump wzp6_ee_mumuH_ecm240_CLD_REC.edm4hep.root | grep -E "PandoraPFOs|SiTracks_Refitted|PandoraStartVertices"
```

**Workarounds applied in `python/reco/reco_steering.py`:**

| Fix | Description |
|-----|-------------|
| [Fix 3](FIXES.md#fix-3--execopenread-does-not-set-__file__-for-the-executed-code) | Pass explicit `__file__` into `exec()` so CLDReconstruction.py resolves sub-modules correctly |
| [Fix 4](FIXES.md#fix-4--cldconfigs-pandorapfa-requires-cwd--cldconfigcldconfig) | `os.chdir()` into CLDConfig before exec'ing, compute all paths from `__file__` |

**Known CLDConfig issue (not patched):**

> [Fix 5](FIXES.md#fix-5--cldconfigs-mytrackchecker-crashes-on-events-with-0-tracks) —
> `MyTrackChecker` crashes on events with 0 reconstructed tracks
> (`vector::_M_range_check`), causing the job to exit with error code 6.
> Events processed before the crash are preserved in the output file.

### Step 3 — Timing ntuple

Reads the REC file and writes ROOT TTrees with per-track timing information.
The `TrackTimingNtupler` algorithm:

1. Iterates over `PandoraStartVertices` and `PandoraPFOs`
2. For each charged PFO, finds the associated `SiTracks_Refitted` entry
3. Retrieves the digitised time of the last tracker hit
4. Propagates it back to the interaction point via helix geometry
5. Fills four TTrees: `tracks`, `clusters`, `particles`, `vertices`

```bash
cd $REPO
k4run python/analysis/analysis_steering.py \
      --IOSvc.Input $REPO/wzp6_ee_mumuH_ecm240_CLD_REC.edm4hep.root
```

Output: `cld_timing_output.root`

Quick check in Python:

```python
import ROOT
f = ROOT.TFile("cld_timing_output.root")
t = f.Get("tracks")
print(t.GetEntries(), "events")
t.GetEntry(0)
print("t0 [ns]:", list(t.t0)[:5])
print("path [mm]:", list(t.path)[:5])
```

Expected: `t0` values of order −1 to −10 ns (helix propagation time from the
outermost hit to the IP); `path` values of order 100–2000 mm.

**Workarounds applied in `python/analysis/analysis_steering.py`:**

| Fix | Description |
|-----|-------------|
| [Fix 6](FIXES.md#fix-6--k4fwcore-blocks-applicationmgr-and-iosvc-imports-from-configurables) | `ApplicationMgr` and `IOSvc` must be imported from `k4FWCore`, not `Configurables` |
| [Fix 7](FIXES.md#fix-7--warning-output-level-constant-not-in-scope) | `WARNING` constant imported from `Gaudi.Configuration` |
| [Fix 8](FIXES.md#fix-8--gaudconfiosvc-does-not-exist) | `GaudiConf` module removed; use `from k4FWCore import IOSvc` |
| [Fix 9](FIXES.md#fix-9----inputfiles-is-not-a-recognised-k4run-flag-for-standalone-analysis-jobs) | Input files passed via `--IOSvc.Input`, not `--inputFiles` |
| [Fix 10](FIXES.md#fix-10--tracktimingntupler-configurable-not-found-without-pythonpath) | `PYTHONPATH` must include `install/python` for `TrackTimingNtupler` configurable |

---

## How timing is enabled

`DDPlanarDigiProcessor` already supports time smearing — these parameters are
simply not set in the default CLDConfig `TrackingDigi.py`:

| Parameter | Effect |
|-----------|--------|
| `ResolutionT` | Gaussian smearing of the hit time [ns] |
| `UseTimeWindow` | Reject hits outside `[TimeWindowMin, TimeWindowMax]` |
| `CorrectTimesForPropagation` | Subtract light-travel time from IP so the stored time represents the particle emission time |

Per-subdetector resolutions used in this repository:

| Subdetector | `ResolutionT` |
|-------------|---------------|
| Vertex Barrel / Endcap | 30 ps |
| Inner Tracker Barrel / Endcap | 60 ps |
| Outer Tracker Barrel / Endcap | 100 ps |

---

## Timing source options

The `TimingSource` property of `TrackTimingNtupler` controls which time
measurement is propagated to the IP:

| `TimingSource` | What is propagated | EDM4HEP accessor |
|---|---|---|
| `tracker` (default) | Raw digitised time of the last tracker hit | `TrackerHit.getTime()` |
| `trackstate` | Fitted track time at the AtLastHit TrackState (falls back to `tracker` if zero) | `TrackState.time` |
| `calorimeter` | Average calorimeter hit time; -99 sentinel in track branches | `CalorimeterHit.getTime()` |

**Recommendation:** Use `"tracker"` with the default CLDConfig
ConformalTracking+KalmanFitter, which does not populate `TrackState.time`.
Use `"trackstate"` when running with ACTS-based tracking (`k4ActsTracking`),
which propagates time through the fitter and sets `TrackState.time` correctly.

**Note on EDM4HEP format:** `ReconstructedParticle`, `Cluster`, and `Track`
do not carry a `time` member in the current EDM4HEP schema.  The ntupler
works around this by reading times directly from `TrackerHit`, `TrackState`,
and `CalorimeterHit`.

---

## Output ROOT TTrees

All four trees are written to `cld_timing_output.root`.  One entry per event.

### `tracks`

| Branch | Type | Description |
|--------|------|-------------|
| `time` | `vector<float>` | Raw hit time at the last tracker hit [ns] |
| `t0` | `vector<float>` | Hit time propagated to the IP [ns] |
| `path` | `vector<float>` | Helix path length from last hit to IP [mm] |
| `beta` | `vector<float>` | β = p/E (pion mass assumed) |
| `pt` | `vector<float>` | Transverse momentum [GeV/c] (from AtIP TrackState) |
| `zip` | `vector<float>` | z-impact parameter at IP (= Z0 of AtIP TrackState) |
| `trk_D0/phi/omega/Z0/tanLambda` | `vector<float>` | Perigee parameters at AtLastHit |
| `trk_refPointX/Y/Z` | `vector<float>` | Reference point of AtLastHit TrackState [mm] |

### `clusters`

| Branch | Type | Description |
|--------|------|-------------|
| `energy` | `vector<float>` | Cluster energy [GeV] |
| `x/y/z` | `vector<float>` | Cluster centroid [mm] |
| `time` | `vector<float>` | Average calorimeter hit time [ns] |
| `propTime` | `vector<float>` | Track-to-cluster propagation time [ns] (-99 if >1 track) |
| `propPath` | `vector<float>` | Track-to-cluster path length [mm] (-99 if >1 track) |
| `hits_x/y/z/time` | `vector<vector<float>>` | Per-hit position [mm] and time [ns] |

### `particles`

| Branch | Type | Description |
|--------|------|-------------|
| `tracks` | `vector<vector<int>>` | Indices into the `tracks` tree |
| `clusters` | `vector<vector<int>>` | Indices into the `clusters` tree |
| `hasVertex` | `vector<bool>` | True if particle belongs to a reconstructed vertex |

### `vertices`

| Branch | Type | Description |
|--------|------|-------------|
| `x/y/z` | `vector<float>` | Vertex position [mm] |
| `time` | `vector<float>` | Inverse-variance weighted mean track t0 [ns] |
| `timeErr` | `vector<float>` | Uncertainty on vertex time [ns] |
| `particles` | `vector<vector<int>>` | Indices into the `particles` tree |

---

## Adding a dedicated timing layer

To study a new timing subdetector (e.g. a dedicated Si timing layer):

1. Add a new DD4hep XML compact file describing the geometry (see the
   [Geometry tutorial](https://hep-fcc.github.io/fcc-tutorials/master/full-detector-simulations/Geometry/Geometry.html)).
2. Include it in the CLD compact file or pass it as an additional
   `--compactFile` to ddsim.
3. Add a new `DDPlanarDigiProcessor` block for the new subdetector in
   `python/reco/TrackingDigi_withTiming.py`.

---

## Future improvements

- **ACTS time-aware tracking:** `k4ActsTracking` propagates time through its
  Kalman fitter and properly sets `TrackState.time`.  Switching CLDConfig's
  tracking to ACTS would make the `"trackstate"` timing mode more accurate.
- **EDM4HEP format evolution:** Once `ReconstructedParticle` or `Track` gain
  a `time` member, the ntuple approach could be replaced by storing times
  directly in the reconstruction collections.
- **Timing-based vertexing:** After validating that track `t0` values are
  consistent within a vertex, a CLUE- or Gaussian-mixture-based time
  vertexer could be integrated.

---

## References

- [FCC full-sim tutorial](https://hep-fcc.github.io/fcc-tutorials/master/full-detector-simulations/README.html)
- [FCC-ee general overview](https://hep-fcc.github.io/fcc-tutorials/master/full-detector-simulations/FCCeeGeneralOverview/FCCeeGeneralOverview.html)
- [Geometry modification tutorial](https://hep-fcc.github.io/fcc-tutorials/master/full-detector-simulations/Geometry/Geometry.html)
- [CLDConfig](https://github.com/key4hep/CLDConfig)
- [k4geo](https://github.com/key4hep/k4geo)
- [EDM4HEP Doxygen](https://edm4hep.web.cern.ch)
- [DD4hep documentation](https://dd4hep.web.cern.ch/dd4hep/)
