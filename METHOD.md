# Method: Timing Information in the CLD Full-Simulation Chain

This document describes how the standard CLD full-simulation chain (without this repository)
handles — or rather does not handle — timing information, what collections it produces that
the new code can read, what `TrackTimingNtupler` then does with those collections, and how
the final output differs from what the original stack provided.

---

## 1. Coordinate system and units

All positions are in **millimetres** and all times are in **nanoseconds**.
The speed of light is defined as:

```cpp
constexpr float C_MM_PER_NS = 299.792458f;  // mm/ns
```

Track parameters follow the LCIO/EDM4HEP perigee convention:

| Parameter | Symbol | Meaning |
|-----------|--------|---------|
| `D0` | d₀ | signed transverse impact parameter [mm] |
| `phi` | φ₀ | azimuthal angle of momentum at perigee [rad] |
| `omega` | ω | signed curvature 1/R [mm⁻¹]; sign follows charge × Bz |
| `Z0` | z₀ | longitudinal impact parameter at perigee [mm] |
| `tanLambda` | tan λ | tangent of dip angle (= pz/pT) |
| `referencePoint` | (x₀, y₀, z₀) | 3D point to which D0 and Z0 refer [mm] |

A `TrackState` is a snapshot of the track parameters at a specific location along the track.
The `TrackStateLocation` enum (defined in `include/TrackTimeUtils.h`) labels where:

| Value | Name | Where |
|-------|------|-------|
| 0 | `AtOther` | unspecified |
| 1 | `AtIP` | interaction point |
| 2 | `AtFirstHit` | innermost fitted hit |
| 3 | `AtLastHit` | outermost fitted hit |
| 4 | `AtCalorimeter` | extrapolation to calorimeter face |
| 5 | `AtVertex` | fitted vertex position |

---

## 2. The original software stack

### 2.1 Simulation (ddsim)

The simulation step is shared between the original stack and this repository.  `ddsim` runs
Geant4 on the generator-level event using the CLD o2\_v07 geometry.

The sensitive-detector action for tracker subdetectors is `Geant4TrackerWeightedAction`,
which accumulates all Geant4 sub-steps that deposit energy in a single sensitive volume and
stores a single `SimTrackerHit` with:

- **position**: energy-weighted average of all sub-step positions
- **time**: energy-weighted average of all sub-step arrival times, measured from t = 0 at the
  hard-scatter vertex

The stored time is therefore the physical time at which the ionising particle crossed that
sensor layer.  For a 29 GeV/c muon at β ≈ 1, a hit at radius r = 1500 mm arrives at
t ≈ r/c ≈ 5 ns; the outermost hits are always later than the innermost ones.

These `SimTrackerHit::time` values are the Geant4 ground-truth times and are present
regardless of what the digitisation step does with them.

### 2.2 Default digitisation: CLDConfig TrackingDigi.py

The default CLDConfig `TrackingDigi.py` runs six `DDPlanarDigiProcessor` instances
(one per tracker subdetector: VXD barrel/endcap, inner tracker barrel/endcap, outer
tracker barrel/endcap).  These processors smear hit positions according to `ResolutionU`
and `ResolutionV`, but **no timing parameters are set**.

`DDPlanarDigiProcessor`'s built-in timing parameters (`ResolutionT`,
`CorrectTimesForPropagation`, `UseTimeWindow`) exist in the code but are simply absent from
the default CLDConfig configuration.  When they are absent, the processor copies the Geant4
truth time into `TrackerHit::time` without any smearing or correction — or, depending on
the processor version, leaves `TrackerHit::time = 0`.

In either case the time values in the digitised hit collections are **not suitable for
timing analysis**: they are either unsmeared truth times (no detector resolution effects)
or zero.

### 2.3 Default track reconstruction

After digitisation the hits are passed through:

1. **ConformalTracking** — pattern recognition in the conformal (u, v) plane
2. **KalmanFitter** — track parameter refinement for each candidate
3. **PandoraPFA** — particle-flow: matches tracks to calorimeter clusters, creates
   `ReconstructedParticle` objects

The output EDM4HEP file contains the collections listed below.  The original stack does
not add any timing analysis on top of these.

### 2.4 What the original stack provides as input to the new timing code

The new `TrackTimingNtupler` algorithm reads exactly the same reconstruction output that
CLDConfig has always produced.  No changes are made to the reconstruction itself.  The
relevant collections are:

#### PandoraStartVertices (`edm4hep::VertexCollection`)

Each `Vertex` object contains:
- `getPosition()` → `edm4hep::Vector3f` — 3D position of the reconstructed vertex [mm]
- `getParticles()` → list of `ReconstructedParticle` objects that were assigned to this vertex

This collection provides the spatial anchor for vertex-time computation: instead of
propagating a track time to the nominal IP (0, 0, 0), the new code propagates to the
actual reconstructed vertex position.

#### PandoraPFOs (`edm4hep::ReconstructedParticleCollection`)

Each `ReconstructedParticle` contains:
- `getTracks()` → list of associated fitted `Track` objects (non-empty for charged PFOs)
- `getClusters()` → list of associated calorimeter `Cluster` objects
- `getReferencePoint()` → reference position [mm]
- `getCharge()` → electric charge

**Critical limitation:** `ReconstructedParticle` has **no `time` field** in the current
EDM4HEP schema.  The same applies to the `Track` and `Cluster` objects it links to.
Time information can only be retrieved from the lower-level objects described next.

#### SiTracks\_Refitted (accessed via PandoraPFOs' `getTracks()`)

Each `Track` carries multiple `TrackState` objects, one per location listed in Section 1.
The two states used by the new code are:

- **`AtIP` (location = 1):** The track parameters extrapolated back to the interaction
  point.  Its `Z0` gives the longitudinal impact parameter, which the new code stores
  in the `zip` branch.  Its `omega` and `tanLambda` give the momentum at the IP,
  which is used for the pT and β calculation.

- **`AtLastHit` (location = 3):** The track parameters at the outermost fitted hit.
  Its `referencePoint` is the 3D position of that outermost hit.  Its perigee parameters
  (D0, phi, omega, Z0, tanLambda) describe the local helix at that point and are used
  to compute the helix path back to the IP or vertex.  Its `time` field (a `float`)
  is set by the track fitter if time-aware fitting is used; **CLDConfig's KalmanFitter
  does not set it**, so `TrackState.time = 0` in all standard CLDConfig jobs.

Each `Track` also carries its digitised hits via `getTrackerHits()`, which returns the
`TrackerHitPlane` objects that were used in the fit.  The **last element**
(`track.getTrackerHits().back()`) is the outermost hit, whose `getTime()` returns the
digitised hit time from `DDPlanarDigiProcessor`.

In the original stack (without timing parameters in the digitiser), this value is
either unsmeared or zero.  **With `TrackingDigi_withTiming.py` enabled (see Section 3.1),
it becomes a physically meaningful, Gaussian-smeared, propagation-corrected time.**

#### Calorimeter hits (accessed via PandoraPFOs' `getClusters()`)

Each `Cluster` carries its constituent `CalorimeterHit` objects via `getHits()`.  Each hit
provides `getTime()` [ns] and `getPosition()` [mm].  The cluster-level time in the new
code is the arithmetic mean over all constituent hit times.

Unlike the tracker, calorimeter hit times are already meaningful in the original stack
(Geant4 deposits them faithfully and the calorimeter digitiser does not zero them out).

---

## 3. What the new code adds

### 3.1 Enabling timing in the digitisation

The file `python/reco/TrackingDigi_withTiming.py` re-declares all six
`DDPlanarDigiProcessor` instances and adds the timing parameters.  It is exec'd in the
reconstruction steering file *after* CLDReconstruction.py, so its declarations replace
the default ones.

#### ResolutionT — Gaussian smearing

Each processor now receives a `ResolutionT` value:

| Subdetector | ResolutionT |
|-------------|-------------|
| Vertex Barrel / Endcap | 0.03 ns (30 ps) |
| Inner Tracker Barrel / Endcap | 0.06 ns (60 ps) |
| Outer Tracker Barrel / Endcap | 0.10 ns (100 ps) |

The processor draws a Gaussian random number with σ = ResolutionT and adds it to the
Geant4 truth time.  The result is stored in `TrackerHit::time`.

#### CorrectTimesForPropagation — removing light-travel time from IP

When enabled, the processor subtracts the straight-line light-travel time from the origin
to the hit position:

```
TrackerHit::time = (Geant4 truth time) + Gauss(0, ResolutionT) − |r| / c
```

After this correction, a prompt particle with β ≈ 1 produced at the IP at t = 0 will have
`TrackerHit::time ≈ Gauss(0, σ_T)`, i.e., a small random offset around zero rather than a
large positive value proportional to the flight distance.  This is the quantity that
the analysis propagates back along the helix to reconstruct `t0`.

#### UseTimeWindow — rejection of out-of-time hits

Hits outside `[TimeWindowMin, TimeWindowMax]` (set to ±3σ) are discarded before being
added to the digitised hit collection, suppressing out-of-time backgrounds.

| Subdetector | Window |
|-------------|--------|
| VXD | ±0.09 ns |
| Inner Tracker | ±0.18 ns |
| Outer Tracker | ±0.30 ns |

### 3.2 The TrackTimingNtupler algorithm

`TrackTimingNtupler` (implemented in `src/TrackTimingNtupler.cpp`) is a Gaudi `Consumer`
algorithm that reads `PandoraStartVertices` and `PandoraPFOs` and writes ROOT TTrees.

It runs inside a standard `k4run` job after the full reconstruction is complete; it does
not modify any reconstruction collection.

#### Per-event processing

For each event the algorithm executes `operator()`:

**Step 1 — Vertex-associated particles:**
Iterate over all vertices in `PandoraStartVertices`.  For each vertex, iterate over its
linked particles.  For each charged particle's tracks:
1. Find the `AtLastHit` TrackState (`ts2`) and `AtIP` TrackState (`ts1`)
2. Retrieve the digitised hit time: `time = track.getTrackerHits().back().getTime()`
   (or `ts2.time` if `TimingSource = "trackstate"`)
3. Compute the helix path and flight time from `ts2` to the vertex position:
   `[path, deltaT] = computeHelixPathAndTimeToPoint(ts2, vertex.getPosition())`
4. Propagated time: `t0 = time − deltaT`
5. Compute momentum: `[pT1, p1] = computeMomentum(ts1, Bz)`,
   `[pT2, p2] = computeMomentum(ts2, Bz)`
6. Compute β = p₂ / √(p₂² + m_π²) (pion mass hypothesis)
7. Record the particle as vertex-associated (`p_isVertexAssociated = true`)
8. Collect `t0` into a per-vertex list

After all particles: compute the inverse-variance weighted mean of the per-vertex `t0`
values (with σ = 0.03 ns per track) and store it as `v_time / v_timeErr`.

**Step 2 — Unassociated particles:**
Iterate over all PFOs.  Skip those already processed in Step 1 (tracked via
`std::unordered_set<int> usedParticles`).  For each remaining charged PFO, run the same
per-track computation but propagate to the origin `{0.f, 0.f, 0.f}` instead of a vertex
position.  Record `p_isVertexAssociated = false`.

**Step 3 — Clusters (both loops):**
For each cluster of each PFO (processed in both Step 1 and Step 2):
1. Compute cluster time as arithmetic mean of `CalorimeterHit.getTime()` over all hits
2. If the PFO has exactly one track, compute the helix path from `ts2` to the cluster
   centroid: `[clusPath, clusDeltaT] = computeHelixPathAndTimeToPoint(ts2, cluster.getPosition())`
3. Store `clusDeltaT` as `propTime` and `clusPath` as `propPath`
4. If the PFO has 0 or >1 tracks, store −99 sentinels

**Step 4 — Fill all four TTrees.**

#### The helix geometry

The helix arc-length calculation is in `src/TrackTimeUtils.cpp` (declared in
`include/TrackTimeUtils.h`).  For a track with curvature ω, impact parameter D0, azimuthal
angle φ₀, and reference point (x₀, y₀, z₀), the circle centre in the xy-plane is:

```
xc = x₀ + (D0 + R) · sin(φ₀)
yc = y₀ − (D0 + R) · cos(φ₀)    where R = 1/|ω|
```

The azimuthal angle of a point P around the circle centre is:

```
φ(P) = atan2(P.y − yc, P.x − xc)
```

The 3D arc length from the reference point to the target is:

```
pathLength = |Δφ / ω| · √(1 + tan²λ)
```

where Δφ = φ(target) − φ(ref), normalised to [−π, π].  The √(1 + tan²λ) factor accounts
for the helical pitch along z.  For nearly straight tracks (|ω| < 10⁻⁹) the code falls
back to a Euclidean distance.

The flight time is:

```
deltaT = pathLength / (β · c)
```

with the default β = 1.0 (massless / ultra-relativistic approximation).

#### Momentum from curvature

```
pT = a · |Bz / ω|     [GeV/c],    a = 3×10⁻⁴ GeV mm⁻¹ T⁻¹
p  = pT · √(1 + tan²λ)
β  = p / √(p² + m_π²)             pion mass hypothesis, m_π = 0.13957 GeV/c²
```

The field `Bz` is configurable via the `MagneticField` property (default 2.0 T).
`pT` is computed from the `AtIP` TrackState so that it represents the momentum at the
vertex, not at the outermost hit (these differ for tracks that lose energy through the
tracker material).

#### Timing source selection

The `TimingSource` property (default `"tracker"`) controls which time value is propagated:

| `TimingSource` | Source of `time` | When to use |
|----------------|-----------------|-------------|
| `"tracker"` | `track.getTrackerHits().back().getTime()` — last digitised hit | Default CLDConfig (KalmanFitter does not set `TrackState.time`) |
| `"trackstate"` | `ts2.time` (AtLastHit), falls back to `"tracker"` if zero | ACTS-based tracking (`k4ActsTracking`), which does time-aware fitting |
| `"calorimeter"` | −99 sentinel in track branches; cluster times still filled normally | Calorimeter-only timing studies |

---

## 4. What results from the new code

The algorithm writes `cld_timing_output.root` containing four ROOT TTrees.  One entry per
event; each branch is a `vector<float>` (or `vector<vector<float>>`) with one element per
object.

### 4.1 `tracks` tree

| Branch | Description |
|--------|-------------|
| `time` | Raw digitised time of the last tracker hit [ns] (or `TrackState.time` for `"trackstate"` mode) |
| `t0` | Time propagated to the IP or vertex position: `time − deltaT` [ns] |
| `path` | Helix arc length from the last hit to the target [mm] |
| `beta` | β = p/E under pion mass hypothesis |
| `pt` | Transverse momentum from the AtIP TrackState [GeV/c] |
| `zip` | z-impact parameter at the IP: `ts1.Z0` [mm] |
| `trk_D0/phi/omega/Z0/tanLambda` | Perigee parameters at the AtLastHit TrackState |
| `trk_refPointX/Y/Z` | Reference point of the AtLastHit TrackState [mm] |

**Physical meaning of `t0`:**  With `CorrectTimesForPropagation = true` in the digitiser,
`TrackerHit::time` already has the light-travel time `|r|/c` subtracted.  The analysis
then subtracts the helix flight time `deltaT = path/c` (helix arc, slightly longer than
the straight line `|r|`).  For a prompt particle with β ≈ 1 produced at the IP:

```
t0 = [Gauss(truth, σ_T) − |r|/c] − path/c
   ≈ Gauss(0, σ_T) − (path − |r|) / c
```

For highly relativistic tracks the helix path ≈ straight-line distance, so `(path − |r|)/c`
is small and `t0 ≈ 0 ± σ_T`.  For lower-momentum (more curved) tracks the systematic
offset is larger and `t0` is negative.  In the observed output (4 events),
`t0` ranges from −0.3 to −7.7 ns with `path` from 130 to 2285 mm.

### 4.2 `clusters` tree

| Branch | Description |
|--------|-------------|
| `energy` | Cluster total energy [GeV] |
| `x/y/z` | Cluster centroid position [mm] |
| `time` | Arithmetic mean of constituent `CalorimeterHit.getTime()` [ns] |
| `propTime` | Helix flight time from last tracker hit to cluster centroid [ns]; −99 if ≠ 1 track |
| `propPath` | Helix path from last tracker hit to cluster centroid [mm]; −99 if ≠ 1 track |
| `hits_x/y/z/time` | Per-calorimeter-hit position [mm] and time [ns] (`vector<vector<float>>`) |

### 4.3 `particles` tree

| Branch | Description |
|--------|-------------|
| `tracks` | Global track indices (into the `tracks` tree) for this PFO (`vector<vector<int>>`) |
| `clusters` | Global cluster indices (into the `clusters` tree) for this PFO |
| `hasVertex` | `true` if this PFO belongs to a reconstructed `PandoraStartVertices` vertex |

### 4.4 `vertices` tree

| Branch | Description |
|--------|-------------|
| `x/y/z` | Reconstructed vertex position [mm] |
| `time` | Inverse-variance weighted mean of propagated track `t0` values [ns] |
| `timeErr` | Uncertainty on vertex time: `1/√Σwᵢ` with `wᵢ = 1/(0.03 ns)²` [ns] |
| `particles` | Global particle indices (into the `particles` tree) |

### 4.5 Joining the trees

The global index scheme (`globalTrackIndex`, `globalClusterIndex`, `globalParticleIndex`)
ensures that indices in the `particles` tree uniquely identify rows in the `tracks` and
`clusters` trees within the same event entry:

```python
import ROOT
f = ROOT.TFile("cld_timing_output.root")
tracks    = f.Get("tracks")
particles = f.Get("particles")

tracks.GetEntry(0)     # event 0
particles.GetEntry(0)

for pfo_idx in range(len(particles.hasVertex)):
    track_indices = list(particles.tracks[pfo_idx])
    t0_values = [tracks.t0[i] for i in track_indices]
    print("PFO", pfo_idx, "hasVertex =", particles.hasVertex[pfo_idx],
          "t0 =", t0_values)
```

---

## 5. Comparison: original stack vs new code

| Aspect | Original stack | New code (this repository) |
|--------|---------------|---------------------------|
| `TrackerHit::time` | Unsmeared Geant4 truth time or 0 | Gaussian-smeared, propagation-corrected |
| Detector time resolution | Not modelled | 30/60/100 ps per subdetector |
| Propagation-delay correction | Not applied | Applied by digitiser (`CorrectTimesForPropagation`) |
| `TrackState.time` | Always 0 (KalmanFitter does not set it) | Still 0 with default CLDConfig; non-zero with ACTS |
| Timing analysis output | None | `tracks`, `particles`, `clusters`, `vertices` ROOT TTrees |
| Track time at IP (`t0`) | Not available | Available for every charged PFO |
| Vertex time | Not available | Inverse-variance weighted mean of track `t0` values |
| Track-to-cluster flight time | Not available | Available for single-track PFOs |
| Per-subdetector hit times | Not stored in output | Per-hit time stored in `clusters.hits_time` |
| Configurable B field | N/A | `MagneticField` property (default 2.0 T) |
| Configurable timing source | N/A | `TimingSource` property: `tracker` / `trackstate` / `calorimeter` |
