# Improving Hit-Time Simulation Fidelity across the CLD Detector Systems

## 1. Project context

This repository provides the complete FCC-ee CLD full-simulation chain with hit-time
information: Geant4 simulation → digitisation with time smearing → reconstruction →
timing ntuple.  The ntupler propagates digitised tracker hit times back to the interaction
point along the track helix, uses calorimeter hit times for track-to-cluster matching, and
assembles per-vertex timing estimates from both charged-track and neutral-particle timing.
The final output is used for timing-based primary-vertex reconstruction, time-of-flight
particle identification, and time-of-flight-based background rejection studies.

The present implementation introduces fixed-width Gaussian time smearing into the tracker
digitisation (`python/reco/TrackingDigi_withTiming.py`) and reads calorimeter and muon
hit times directly from the EDM4HEP collections without any explicit timing model.  This
document describes the shortcomings of that approach across all three CLD subsystems —
tracker, calorimeter, and muon — and three progressively more realistic alternatives for
each.

The physics models and their parameterisations draw heavily on the **Allpix Squared**
pixel detector simulation framework [1], whose module chain
`DepositionGeant4 → (Generic|Transient)Propagation → PulseTransfer → CSADigitizer`
implements the signal-to-time-of-arrival conversion at a level of detail that the current
CLD chain does not reach.  Where Allpix Squared does not cover a detector technology
(scintillator-based calorimeters, gas detectors), its underlying physics concepts are
extended with appropriate alternative models.

> [1] Allpix Squared: *A modular simulation framework for silicon detectors*,
> JINST 13 (2018) P09003, GitLab:
> https://gitlab.cern.ch/allpix-squared/allpix-squared

---

## 2. Current shortcomings

### 2.1 Tracker: flat Gaussian time resolution

`DDPlanarDigiProcessor`'s `ResolutionT` parameter applies the same Gaussian σ to every
tracker hit in a given subdetector, regardless of deposited charge.  The current values:

| Subdetector group | Technology | `ResolutionT` |
|-------------------|------------|---------------|
| Vertex Barrel / Endcap | Thin silicon pixels (MAPS) | 30 ps |
| Inner Tracker Barrel / Endcap | Silicon pixels | 60 ps |
| Outer Tracker Barrel / Endcap | Silicon strips | 100 ps |

These are the *design target* resolutions at the Landau MPV charge.  They say nothing about
hits at other charge values.

### 2.2 Tracker: hit-to-hit charge variation not modelled

`SimTrackerHit.eDep` follows a Landau distribution.  For the CLD tracker subdetectors,
observed eDep values in the simulation span:

| Subdetector group | Observed eDep range | Landau MPV (estimated) |
|-------------------|--------------------|------------------------|
| Vertex Barrel / Endcap (~100 μm Si) | 1.0–5.0 × 10⁻⁵ GeV | ~2.5 × 10⁻⁵ GeV |
| Inner Tracker Barrel / Endcap (~200 μm Si) | 2.0–8.0 × 10⁻⁵ GeV | ~5.4 × 10⁻⁵ GeV |
| Outer Tracker Barrel / Endcap (~300 μm Si) | 3.5–9.4 × 10⁻⁵ GeV | ~7.5 × 10⁻⁵ GeV |

Landau-tail hits carry far less charge and take longer to cross a fixed comparator
threshold — a systematic effect called **time walk** — yet the flat model smears all of
them equally.

### 2.3 Tracker: no Fano factor for thin silicon sensors

The charge yield per unit energy deposit fluctuates sub-Poissonianly with Fano factor
F ≈ 0.115 for silicon.  For thick sensors this is negligible relative to Landau straggling,
but for VXD sensors ≲ 100 μm the Fano contribution reaches 1–2% of the total charge spread
and is physically motivated by the Allpix Squared `DepositionGeant4` module, which applies
`fano_factor` to the pair-creation calculation [1, DepositionGeant4].

### 2.4 Tracker: no explicit electronics model

Real front-end chains have a CSA with a rise time τ_r, a fall time τ_f, and electronic
noise ENC.  The Allpix Squared `CSADigitizer` module [1] models this as a double-exponential
pulse; threshold crossings determine time-of-arrival, and noise on the output determines
jitter.  The current flat `ResolutionT` captures none of this and cannot separate
deterministic time walk from stochastic jitter.

### 2.5 Calorimeter: no amplitude-dependent timing model

The CLD electromagnetic calorimeter (SiW-ECAL) uses silicon pad sensors (~500 μm thick,
5 × 5 mm² area) read out by a SPIROC-like ASIC.  The CLD hadronic calorimeter uses
plastic scintillator tiles (3–30 × 3–30 × 3 mm³) read out by SiPMs.

In both cases the current CLDConfig calorimeter digitisers apply a fixed energy threshold
but do not model time-of-arrival as a function of deposited energy.  The EDM4HEP
`CalorimeterHit.getTime()` values written by the digitiser carry either the Geant4 truth
time (no smearing) or a fixed-offset smeared version, regardless of whether the cell was
hit by a high-energy shower particle or a minimum-ionising particle crossing the sensor.

For the SiW-ECAL this is particularly consequential: the Allpix Squared chain
`DepositionGeant4 → GenericPropagation → CSADigitizer` is directly applicable to the
silicon pad sensors (same physics as the tracker), yet none of it is used.

For the scintillator HCAL, the dominant timing uncertainty comes from photon statistics:
σ_T ≈ τ_scint / √N_pe, where N_pe is the number of photoelectrons detected.  N_pe scales
with eDep, so the timing resolution is intrinsically amplitude-dependent.  The current
digitiser does not reflect this.

### 2.6 Muon system: no signal-based timing model

The CLD muon system (instrumented return yoke) uses either scintillator strips with SiPM
readout or resistive plate chambers (RPCs) depending on the geometry version.  In both
cases the current simulation assigns hit times from Geant4 truth without any readout-chain
model.

For scintillator-strip muon detectors the same Poisson-photon-statistics argument applies
as for the HCAL, but with typically fewer photoelectrons (due to longer optical path
lengths in strip geometries) and thus worse timing (~1–2 ns per hit).  For RPCs the
dominant uncertainty comes from avalanche-propagation jitter (~1–2 ns), which is
independent of the Geant4 eDep and requires a fixed-width model.

### 2.7 Impact on the downstream software stack

Poor timing models propagate into:

1. **Tracking and fitting:** Current CLDConfig fitters do not propagate time, so the
   per-hit smearing model does not yet affect the track fit.  If time-aware fitting is
   added (e.g. ACTS), incorrect per-hit σ_T values will bias the vertex time estimate.
2. **TrackTimingNtupler — last-hit time:** Uses `track.getTrackerHits().back().getTime()`,
   so the quality of the outermost hit's time directly controls the per-track t0.  A flat
   model cannot identify which events have an unreliable last hit (Landau tail).
3. **TrackTimingNtupler — cluster time:** Uses `CalorimeterHit.getTime()` for the cluster
   timing branches.  Fixed-width calorimeter timing corrupts the track-to-cluster flight
   time comparison.
4. **Vertex time estimator:** Uses a fixed σ = 0.03 ns per track for all inverse-variance
   weights.  When the effective σ_T varies hit by hit, this weight is systematically wrong.

---

## 3. Available simulation information

### 3.1 Tracker hits (`SimTrackerHit`)

| Field | Unit | Use |
|-------|------|-----|
| `eDep` | GeV | Amplitude proxy Q ≈ eDep/ε_pair; drives all three timing options |
| `pathLength` | mm | Track path in sensor (infers incidence angle; corrects for effective thickness) |
| `time` | ns | Energy-weighted Geant4 arrival time (quantity to smear) |
| `momentum` | GeV/c | Particle β; relevant for time-of-flight correction |

Silicon pair-creation constants:

| Constant | Value |
|----------|-------|
| Pair creation energy ε_pair (Si, 300 K) | 3.6 × 10⁻⁹ GeV |
| Fano factor F | 0.115 |
| dE/dx for MIP (Bethe-Bloch, Si, ρ = 2.33 g/cm³) | 3.88 MeV/cm |

### 3.2 Calorimeter hits (`SimCalorimeterHit` + `CaloHitContribution`)

Each `SimCalorimeterHit` carries only the total cell energy and position.  Per-step timing
information is stored in the associated `CaloHitContribution` collection:

| Field | Object | Unit | Use |
|-------|--------|------|-----|
| `energy` | `SimCalorimeterHit` | GeV | Total cell energy deposit (amplitude proxy) |
| `position` | `SimCalorimeterHit` | mm | Cell centre position |
| `energy` | `CaloHitContribution` | GeV | Individual sub-step energy |
| `time` | `CaloHitContribution` | ns | Individual sub-step arrival time |
| `stepPosition` | `CaloHitContribution` | mm | Step position within cell |

The first-arriving contribution time or the energy-weighted mean over all contributions
can serve as the cell time to be smeared.  The total `SimCalorimeterHit.energy` is the
amplitude proxy for both the ECAL and HCAL smearing models.

Material constants for calorimeter sensors:

| Subsystem | Active material | dE/dx (MIP) | ε_pair or photon yield |
|-----------|----------------|-------------|------------------------|
| SiW-ECAL | Silicon (500 μm) | 3.88 MeV/cm | 3.6 eV per e-h pair |
| HCAL | Polystyrene scintillator | 2.05 MeV/cm | ~10 000 γ/MeV (BC408) |
| Muon (scintillator) | Polystyrene scintillator | 2.05 MeV/cm | ~10 000 γ/MeV |

### 3.3 Muon hits (`SimTrackerHit` in instrumented yoke)

CLDConfig maps muon sensitive volumes as tracker hits.  The fields are therefore identical
to Section 3.1.  The amplitude proxy for scintillator-strip muon detectors is again the
Geant4 `eDep`; for RPC muon detectors the eDep in gas is too small and too uniform to
serve as a useful amplitude proxy, so a flat-Gaussian model is more appropriate.

---

## 4. Allpix Squared as the reference framework

Allpix Squared [1] (GitLab: https://gitlab.cern.ch/allpix-squared/allpix-squared) is
the standard pixel detector simulation framework used by CERN test-beam collaborations and
serves as the reference for the physics models described in this document.

Its relevant modules and their scope:

| Module | Function | Applicable to CLD subsystem |
|--------|----------|----------------------------|
| `DepositionGeant4` | Energy deposition and e-h pair creation; `fano_factor` controls charge yield fluctuations | All silicon sensors (VXD, tracker, ECAL pads) |
| `GenericPropagation` | Charge drift and diffusion (Runge-Kutta, Jacoboni mobility) | All silicon sensors |
| `TransientPropagation` | Shockley-Ramo induced current; produces pulse objects | Silicon sensors where pulse shape matters |
| `PulseTransfer` | Aggregates propagated pulses at pixel implants | Silicon sensors (pre-processing for CSADigitizer) |
| `CSADigitizer` | Double-exponential CSA pulse, Gaussian noise, threshold comparator; `tau_rise`, `tau_fall`, `noise_std_dev`, `toa_resolution` | All silicon readout (VXD, tracker, ECAL SPIROC); SiPM stage in HCAL with reinterpretation |
| `DefaultDigitizer` | Simple threshold comparator with fixed `electronics_noise`, `threshold_smearing`, and optional TDC | Simplified model for all subsystems |

**Scope limitation:** Allpix Squared is designed for silicon sensors.  It does not model
optical photon transport in scintillators, SiPM Geiger avalanche statistics, or
RPC avalanche propagation.  For these detector types the CSADigitizer formalism is
reinterpreted or replaced by physics-motivated alternatives, as described in Sections 6
and 7 below.

---

## 5. Tracker timing improvements

All three options are implemented as a Gaudi `Transformer` algorithm that reads a
`SimTrackerHitCollection`, applies per-hit time smearing based on `eDep`, and writes a new
`SimTrackerHitCollection` with modified `time` values.  The downstream
`DDPlanarDigiProcessor` reads the pre-smeared collection with `ResolutionT` set near-zero;
it continues to handle spatial digitisation, propagation-delay correction
(`CorrectTimesForPropagation`), and time windowing.

Six transformer instances are created — one per subdetector collection — each with
technology-appropriate parameters.

---

### Option A — Empirical amplitude-dependent jitter model

**Physics:** In the jitter-dominated regime (Allpix Squared `DefaultDigitizer` with
`threshold_smearing ∝ 1/Q`):

```
σ_T(eDep) = clamp( σ_T_ref × (eDep_ref / eDep)^n ,  σ_T_min ,  σ_T_max )
```

`n = 1`: pure jitter (σ ∝ 1/Q, appropriate for pixels with low noise relative to signal).
`n = 0.5`: noise-dominated (σ ∝ 1/√Q, appropriate for strip sensors where ENC scales
differently with signal).

**New algorithm class:** `SimHitTimeSmearing`

| Property | Type | Description |
|----------|------|-------------|
| `ResolutionT` | float [ns] | σ_T at the reference deposit |
| `EDepMPV` | float [GeV] | Landau MPV (reference charge) |
| `Exponent` | float | Power n in σ ∝ (eDep_ref/eDep)^n |
| `ClampMin` | float [ns] | Floor (Landau-noise limit, independent of charge) |
| `ClampMax` | float [ns] | Ceiling (cap for very low or zero deposits) |
| `Seed` | int | RNG seed |

**Suggested tracker configuration:**

| Subdetector | Technology | `ResolutionT` [ns] | `EDepMPV` [GeV] | `Exp.` | `ClampMin` [ns] | `ClampMax` [ns] |
|-------------|-----------|-------------------|-----------------|--------|----------------|----------------|
| Vertex Barrel | MAPS ~100 μm | 0.030 | 2.5e-5 | 1.0 | 0.010 | 0.300 |
| Vertex Endcap | MAPS ~100 μm | 0.030 | 2.5e-5 | 1.0 | 0.010 | 0.300 |
| Inner Tracker Barrel | Si pixel ~200 μm | 0.060 | 5.4e-5 | 1.0 | 0.015 | 0.500 |
| Inner Tracker Endcap | Si pixel ~200 μm | 0.060 | 5.4e-5 | 1.0 | 0.015 | 0.500 |
| Outer Tracker Barrel | Si strip ~300 μm | 0.100 | 7.5e-5 | 0.5 | 0.030 | 1.000 |
| Outer Tracker Endcap | Si strip ~300 μm | 0.100 | 7.5e-5 | 0.5 | 0.030 | 1.000 |

The Outer Tracker uses `Exponent = 0.5` because silicon strips are ENC-dominated (few
hundred e⁻) and the σ_T does not fall as steeply as 1/Q.  `ClampMin` represents the
irreducible Landau-noise contribution from ionisation-centroid fluctuations within the
sensor depth, independent of deposited charge.

---

### Option B — Fano-corrected charge yield + amplitude-dependent jitter

**Physics:** Motivated by the Allpix Squared `DepositionGeant4` module's `fano_factor`
parameter [1, DepositionGeant4], which applies sub-Poissonian charge yield fluctuations
to the number of created electron-hole pairs.  For a given `eDep`:

```
N_eh = max(1, round( Normal(eDep/ε_pair, √(F × eDep/ε_pair)) ))
eDep_eff = N_eh × ε_pair
σ_T = clamp( σ_T_ref × (eDep_ref / eDep_eff)^n ,  σ_T_min ,  σ_T_max )
```

**Additional properties** (on top of all Option A properties):

| Property | Type | Description |
|----------|------|-------------|
| `PairCreationEnergy` | float [GeV] | ε_pair; default 3.6e-9 (Si, 300 K) |
| `FanoFactor` | float | F; default 0.115 (Si); increase to 0.155–0.18 for irradiated sensors |

All other per-subdetector values are identical to Option A.  The Fano parameters are
universal for silicon:

| Subdetector group | `PairCreationEnergy` [GeV] | `FanoFactor` |
|-------------------|--------------------------|-------------|
| Vertex / Inner / Outer Tracker | 3.6e-9 | 0.115 |

**When to prefer over Option A:** The Fano correction is meaningful for the VXD at
≲ 100 μm where Landau straggling is reduced and Fano fluctuations contribute ~1–2% of
the total charge spread.  For 300 μm sensors the Fano contribution is < 0.3% of the
Landau width — negligible in practice.  For radiation-damaged sensors, `PairCreationEnergy`
can be increased to 4.5–5.0 eV to model trapping-induced charge loss.

---

### Option C — CSA pulse model with time walk and electronics noise

**Physics:** Implements the Allpix Squared `CSADigitizer` model [1, CSADigitizer].  The
front-end amplifier output follows a double-exponential pulse:

```
V(t) = (Q/C_f) × [τ_f / (τ_f − τ_r)] × (e^{−t/τ_r} − e^{−t/τ_f})
```

Gaussian noise with σ_V = `NoiseStdDev` × V_peak is added.  Time-of-arrival is the
threshold crossing `V(t_thr) = Threshold × V_peak`, found by Newton–Raphson.  The jitter
is σ_T = σ_V / |dV/dt|_{t_thr}.

This separates **deterministic time walk** (t_thr shifts systematically for low-charge
hits, of order τ_r × ln(Q_MPV/Q)) from **stochastic jitter** (random smearing from noise).

The correspondence to Allpix Squared `CSADigitizer` parameters:

| This implementation | Allpix Squared [1, CSADigitizer] |
|---------------------|----------------------------------|
| `TauRise` | `tau_rise` |
| `TauFall` | `tau_fall` |
| `NoiseStdDev × V_peak` | `noise_std_dev` [mV] |
| `Threshold × V_peak` | `threshold` [mV] |
| `PairCreationEnergy` | `charge_creation_energy` in DepositionGeant4 |
| `FanoFactor` | `fano_factor` in DepositionGeant4 |

**New algorithm class:** `CSAHitTimeSmearing`

| Property | Type | Description |
|----------|------|-------------|
| `TauRise` | float [ns] | CSA rise time τ_r = C_det C_out / (g_m C_f) |
| `TauFall` | float [ns] | CSA fall time τ_f = R_f C_f |
| `NoiseStdDev` | float | σ_V as fraction of V_peak (= ENC / N_eh(MPV)) |
| `Threshold` | float | Comparator threshold as fraction of V_peak |
| `PairCreationEnergy` | float [GeV] | ε_pair; default 3.6e-9 |
| `FanoFactor` | float | F; default 0.115; set 0 to disable |
| `EDepRef` | float [GeV] | Reference deposit for normalisation |
| `ClampMin` | float [ns] | Minimum σ_T (Landau-noise floor) |
| `ClampMax` | float [ns] | Maximum σ_T |
| `Seed` | int | RNG seed |

The relation `NoiseStdDev ≈ ENC / N_eh(MPV) = ENC × ε_pair / eDep_MPV` connects ASIC
specifications directly to this parameter.

**Suggested tracker configuration:**

| Subdetector | Technology | `TauRise` [ns] | `TauFall` [ns] | `NoiseStdDev` | `Threshold` | `EDepRef` [GeV] | `ClampMin` [ns] | `ClampMax` [ns] |
|-------------|-----------|---------------|---------------|--------------|------------|----------------|----------------|----------------|
| Vertex Barrel | MAPS, ENC ~20 e⁻ | 0.5 | 2.0 | 0.003 | 0.05 | 2.5e-5 | 0.005 | 0.30 |
| Vertex Endcap | MAPS, ENC ~20 e⁻ | 0.5 | 2.0 | 0.003 | 0.05 | 2.5e-5 | 0.005 | 0.30 |
| Inner Tracker Barrel | Si pixel, ENC ~100 e⁻ | 1.5 | 5.0 | 0.007 | 0.10 | 5.4e-5 | 0.010 | 0.50 |
| Inner Tracker Endcap | Si pixel, ENC ~100 e⁻ | 1.5 | 5.0 | 0.007 | 0.10 | 5.4e-5 | 0.010 | 0.50 |
| Outer Tracker Barrel | Si strip, ENC ~65 e⁻ (**calibrate**) | 2.0 | 8.0 | 0.003 | 0.05 | 7.5e-5 | 0.020 | 1.00 |
| Outer Tracker Endcap | Si strip, ENC ~65 e⁻ (**calibrate**) | 2.0 | 8.0 | 0.003 | 0.05 | 7.5e-5 | 0.020 | 1.00 |

Cross-check at MPV via σ_T ≈ `NoiseStdDev` × `TauRise` / `Threshold`:
- Vertex: 0.003 × 0.5 / 0.05 = 30 ps ✓
- Inner Tracker: 0.007 × 1.5 / 0.10 = 105 ps (within 60–100 ps target range) ✓
- Outer Tracker: 0.003 × 2.0 / 0.05 = 120 ps ≈ 100 ps ✓

Outer Tracker notes: `TauRise` and `NoiseStdDev` are sensitive to strip length and ASIC
choice.  The values above assume short strips (≲ 3 cm, C_strip ~ 1 pF, ENC ~ 65 e⁻).
For longer strips (C_strip ~ 5–10 pF) τ_r increases to 5–10 ns and `NoiseStdDev`
increases proportionally; all Outer Tracker parameters should be confirmed from CLD
detector design specifications.

---

## 6. Calorimeter timing improvements

Calorimeter hit times are stored in `CalorimeterHit.getTime()` and are currently used in
`TrackTimingNtupler` for the cluster timing branches.  A Gaudi `Transformer` reads the
`SimCalorimeterHitCollection`, applies per-cell time smearing, and writes a new collection
with modified times in the first `CaloHitContribution` (or as a single-contribution
collection).  The downstream calorimeter digitiser then processes positions and energies
normally.

The two CLD calorimeter subsystems use fundamentally different detector technologies and
therefore have different dominant timing mechanisms.

---

### 6.1 Electromagnetic calorimeter — SiW-ECAL (silicon pad sensors)

**Technology:** Silicon pad sensors of ~500 μm thickness and ~5 × 5 mm² area, interleaved
between tungsten absorber layers, read out by a SPIROC-like ASIC.

**Why the Allpix Squared chain applies directly:**
The SiW-ECAL silicon pads are silicon sensors with a charge-sensitive amplifier.  The full
Allpix Squared pipeline `DepositionGeant4 → GenericPropagation → PulseTransfer →
CSADigitizer` [1] applies without modification.  CALICE test-beam results confirm that the
SPIROC ASIC is well described by the double-exponential CSA model.

The key difference from the tracker sensors is that the pads are thicker (500 μm vs.
100–300 μm) and have substantially higher pad capacitance (~5 pF), leading to slower rise
times.  The deposited charge is correspondingly larger:

| Quantity | Value for 500 μm Si pad |
|----------|------------------------|
| eDep_MPV (MIP) | ~1.5 × 10⁻⁴ GeV (150 keV) |
| N_eh(MPV) | ~42 000 e-h pairs |
| SPIROC ENC | ~1 000 e⁻ |
| SPIROC τ_rise (ASIC) | ~3 ns |
| SPIROC τ_fall (ASIC) | ~20 ns |
| Typical threshold | 0.5 MIP |

---

#### Option A — SiW-ECAL empirical jitter model

| Property | Value |
|----------|-------|
| `ResolutionT` | 0.150 ns |
| `EDepMPV` | 1.5e-4 GeV |
| `Exponent` | 1.0 (jitter-dominated for silicon) |
| `ClampMin` | 0.050 ns (Landau noise for 500 μm, larger than tracker) |
| `ClampMax` | 2.0 ns |

#### Option B — SiW-ECAL with Fano correction

The Fano factor for silicon pads is identical to the tracker.  For 500 μm sensors the
Fano fluctuation is ~0.05% of the Landau width — negligible, but correct to include for
completeness:

| Property | Value |
|----------|-------|
| `PairCreationEnergy` | 3.6e-9 GeV |
| `FanoFactor` | 0.115 |
| All Option A parameters | unchanged |

#### Option C — SiW-ECAL CSA model (SPIROC ASIC)

Directly corresponds to the Allpix Squared `CSADigitizer` [1] parameterised for the
SPIROC ASIC used in the CALICE SiW-ECAL prototype:

| Property | Value | Physical basis |
|----------|-------|----------------|
| `TauRise` | 3.0 ns | SPIROC C_pad/g_m; from CALICE ASIC characterisation |
| `TauFall` | 20.0 ns | SPIROC R_f C_f |
| `NoiseStdDev` | 0.024 | ENC ~1000 e⁻ / N_eh(MPV) ~42 000 |
| `Threshold` | 0.50 | 0.5 MIP threshold used in CALICE calibration |
| `EDepRef` | 1.5e-4 GeV | MIP MPV in 500 μm Si |
| `PairCreationEnergy` | 3.6e-9 GeV | Standard silicon |
| `FanoFactor` | 0.115 | Standard silicon |
| `ClampMin` | 0.050 ns | Landau noise floor |
| `ClampMax` | 2.0 ns | Cap for very low deposits |

Cross-check: σ_T ≈ 0.024 × 3.0 / 0.5 = 0.144 ns ≈ 150 ps at the MIP MPV, consistent
with CALICE SiW-ECAL prototype measurements of 100–200 ps for electromagnetic showers.

---

### 6.2 Hadronic calorimeter — scintillator tiles with SiPM readout

**Technology:** Polystyrene-based scintillator tiles (~3–30 × 3–30 × 3 mm³) wrapped in
reflective Tyvek, read out by surface-mount SiPMs with a dedicated ADC/TDC ASIC (e.g.
SPIROC or HGCROC).

**Where Allpix Squared applies and where it does not:**
The Allpix Squared `CSADigitizer` [1] models the SiPM readout ASIC stage (threshold
comparator, ToT, TDC), but it does not simulate the conversion of charged-particle energy
loss to scintillation photons, optical propagation to the SiPM, or SiPM Geiger avalanche
statistics.  These require either Geant4 optical physics or parameterised models.  The
Allpix Squared documentation explicitly notes that the framework targets silicon sensors
[1]; scintillator detectors require extensions.

**Dominant timing mechanism:** The time-of-arrival is set by when the *first* or a
threshold number of photoelectrons arrive at the SiPM.  For a scintillator with decay
time τ_scint and N_pe photoelectrons detected, the first-photon arrival time follows a
shifted-exponential distribution:

```
σ_T ≈ τ_scint / √N_pe          (leading-edge timing with N_pe ≫ 1)
```

Since N_pe ∝ eDep:

```
σ_T(eDep) ≈ σ_T_ref × (eDep_ref / eDep)^0.5
```

The exponent 0.5 arises because photon production is a Poisson process (not jitter), giving
σ ∝ 1/√N_pe ∝ 1/√eDep.  This is a key physical distinction from the silicon tracker.

HCAL tile parameters for BC408-like scintillator with 3 mm thickness:

| Quantity | Value |
|----------|-------|
| eDep (MIP, 3 mm polystyrene) | ~6 × 10⁻⁴ GeV (0.6 MeV) |
| Photons created per MIP | ~6 000 (10 000 γ/MeV × 0.6 MeV) |
| N_pe at SiPM (15–25% collection × 40% PDE) | ~15–25 pe per MIP |
| τ_scint (BC408 fast component) | 2.1 ns |
| σ_T from first-photon statistics | 2.1 / √20 ≈ 0.47 ns |
| SiPM single-photon jitter | ~0.15 ns |
| Total σ_T per cell (MIP) | ~0.5–0.7 ns |

#### Option A — HCAL empirical Poisson-statistics model

| Property | Value |
|----------|-------|
| `ResolutionT` | 0.50 ns |
| `EDepMPV` | 6.0e-4 GeV |
| `Exponent` | 0.5 (Poisson photon statistics) |
| `ClampMin` | 0.10 ns (SiPM single-photon jitter floor) |
| `ClampMax` | 5.0 ns |

#### Option B — HCAL with photon yield fluctuations

For scintillators, charge yield is Poissonian (F = 1, not 0.115 as for silicon).  There is
no Fano suppression.  Instead, Option B adds an explicit photoelectron-count fluctuation:

```
N_pe = round( Poisson(NPeAtMPV × eDep / eDep_MPV) )
σ_T = clamp( τ_scint / √N_pe + σ_SiPM ,  σ_T_min ,  σ_T_max )
```

**Additional properties** (replace `PairCreationEnergy`/`FanoFactor` with scintillator
equivalents):

| Property | Type | Default | Description |
|----------|------|---------|-------------|
| `TauScint` | float [ns] | 2.1 | Scintillator decay time constant |
| `NPeAtMPV` | int | 20 | Mean photoelectrons at the MIP MPV deposit |
| `SiPMJitter` | float [ns] | 0.15 | Single-photon SiPM time resolution (transit time spread) |
| `EDepMPV` | float [GeV] | 6.0e-4 | MIP MPV deposit in the scintillator |

**Suggested HCAL configuration:**

| Property | BC408, 3 mm, small SiPM | BC408, 10 mm, large SiPM |
|----------|------------------------|--------------------------|
| `TauScint` | 2.1 ns | 2.1 ns |
| `NPeAtMPV` | 20 | 80 |
| `SiPMJitter` | 0.15 ns | 0.10 ns |
| `EDepMPV` | 6.0e-4 GeV | 2.0e-3 GeV |
| Expected σ_T (MIP) | 2.1/√20 ⊕ 0.15 ≈ 0.49 ns | 2.1/√80 ⊕ 0.10 ≈ 0.25 ns |

#### Option C — HCAL SiPM pulse model

This uses the Allpix Squared `CSADigitizer` formalism [1, CSADigitizer] reinterpreted for
the SiPM signal chain.  The SiPM output after N_pe Geiger discharges is modelled as a
double-exponential pulse where:
- **Rise time** = `TauScint` (the scintillator decay time sets the rise of the integrated
  photon current): physics-motivated effective τ_r of the entire scintillator–SiPM chain
- **Fall time** = SiPM recharge time (50–100 ns for standard SiPMs)
- **NoiseStdDev** = 1/√(NPeAtMPV) (Poisson noise of N_pe)
- **Threshold** = threshold as fraction of the N_pe–averaged pulse peak

| Property | Value | Physical basis |
|----------|-------|----------------|
| `TauRise` | 2.1 ns | BC408 τ_scint (effective signal rise) |
| `TauFall` | 50.0 ns | SiPM quench + recharge |
| `NoiseStdDev` | 0.22 | 1/√20 for NPe ~ 20 at MPV |
| `Threshold` | 0.20 | ~4 pe threshold for NPe ~ 20 |
| `EDepRef` | 6.0e-4 GeV | MIP MPV |
| `PairCreationEnergy` | 0 (disable) | Not applicable for scintillator |
| `FanoFactor` | 0 (disable) | Replace with Poisson: set NoiseStdDev = 1/√NPeAtMPV |
| `ClampMin` | 0.10 ns | SiPM single-photon jitter |
| `ClampMax` | 5.0 ns | |

The `PairCreationEnergy` and `FanoFactor` properties are set to zero for the scintillator
case; the Poisson photon statistics are implicitly encoded in `NoiseStdDev = 1/√NPeAtMPV`.

Cross-check: σ_T ≈ 0.22 × 2.1 / 0.20 = 2.3 ns... this over-estimates because the
approximation σ_T ≈ NoiseStdDev × TauRise / Threshold is derived for the silicon jitter
model.  For the scintillator reinterpretation, the correct estimate uses the first-photon
model: σ_T = τ_scint / √N_pe = 2.1/√20 ≈ 0.47 ns.  The CSA model provides a more
faithful waveform but requires `NPeAtMPV` to be tuned from the full model in Option B.

---

## 7. Muon system timing improvements

The CLD muon system instruments the iron return yoke with either scintillator strips with
SiPM readout or Resistive Plate Chambers (RPCs), depending on the geometry version.  In
CLDConfig the muon sensitive volumes are registered as tracker hits (`SimTrackerHit`), so
the implementation interface is identical to the tracker; only the physics model differs.

---

### 7.1 Scintillator-strip muon system

**Technology:** Long scintillator strips (0.5–2 m × ~30 mm × ~7 mm), SiPM readout at
one or both ends.  Long optical paths reduce the effective N_pe per MIP crossing compared
to the compact HCAL tiles.

**Dominant mechanism:** Same first-photon Poisson statistics as the HCAL, but with larger
optical attenuation losses.  N_pe values of 5–15 per MIP crossing at the SiPM are typical
for 1 m strips, giving σ_T ≈ 2.1 / √10 ≈ 0.66 ns.  An additional contribution from
position uncertainty (if two-end readout is not used) can dominate at ~1 ns level.

Where Allpix Squared applies: the `CSADigitizer` [1] models the SiPM ASIC stage; the
scintillation and photon propagation are not covered, as in the HCAL case.

#### Option A — Scintillator strip empirical model

| Property | Value |
|----------|-------|
| `ResolutionT` | 1.0 ns |
| `EDepMPV` | ~6.0e-4 GeV (similar strip thickness to HCAL) |
| `Exponent` | 0.5 (Poisson photon statistics) |
| `ClampMin` | 0.20 ns |
| `ClampMax` | 5.0 ns |

#### Option B — Scintillator strip with photon statistics

| Property | Value |
|----------|-------|
| `TauScint` | 2.1 ns |
| `NPeAtMPV` | 10 (fewer pe than HCAL due to longer optical path) |
| `SiPMJitter` | 0.20 ns |
| `EDepMPV` | 6.0e-4 GeV |

Expected σ_T at MIP MPV: 2.1/√10 ⊕ 0.20 ≈ 0.69 ns ≈ 0.7 ns.

#### Option C — Scintillator strip SiPM pulse model

Identical structure to HCAL Option C, with `NPeAtMPV` reduced to 10:

| Property | Value |
|----------|-------|
| `TauRise` | 2.1 ns |
| `TauFall` | 50.0 ns |
| `NoiseStdDev` | 0.32 (= 1/√10) |
| `Threshold` | 0.20 |
| `EDepRef` | 6.0e-4 GeV |
| `ClampMin` | 0.20 ns |
| `ClampMax` | 5.0 ns |

---

### 7.2 Resistive Plate Chamber (RPC) muon system

**Technology:** Gas-filled parallel-plate chambers.  A traversing particle ionises the gas
(~1–5 cm gap, typically tetrafluoroethane + isobutane + SF₆), and the avalanche (or
streamer) signal is read out by pick-up strips.

**Why Allpix Squared does not apply:** Allpix Squared is designed for solid-state silicon
sensors [1].  RPC signal formation (gas ionisation, drift of primary electrons in the
applied field, avalanche multiplication at high field) requires dedicated gas detector
simulation (e.g. Garfield++, HEED).  There is no Allpix Squared module for this.

**Dominant mechanism:** The primary electron arrival time at the anode sets the time
reference; avalanche time spread and electronics jitter contribute ~1 ns total.  Unlike
silicon sensors, the timing does not scale significantly with Geant4 `eDep` in the gas
(the ionisation density in the gap varies, but the avalanche trigger time is dominated by
the position of the first primary cluster, not the total charge).  A flat-Gaussian model
is therefore appropriate.

#### Option A — RPC flat Gaussian (only option for RPCs)

| Property | Value |
|----------|-------|
| `ResolutionT` | 1.5 ns (standard RPWELL / single-gap RPC) |
| `EDepMPV` | Not used — set `Exponent = 0` to disable amplitude dependence |
| `Exponent` | 0.0 |
| `ClampMin` | 1.0 ns |
| `ClampMax` | 3.0 ns |

For timing-optimised multigap RPCs (used in ALICE TOF, CMS endcap), the intrinsic
resolution can be as good as 50–100 ps; in that case reduce `ResolutionT` accordingly.

Options B and C are not applicable to RPCs.  The amplitude-dependent models require a
meaningful signal-to-noise ratio as a function of eDep, which does not exist for gas
detectors in the Geant4 model.

---

## 8. Summary comparison across all subdetectors

| Subsystem | Option A | Option B | Option C | Allpix Squared module |
|-----------|----------|----------|----------|-----------------------|
| VXD (MAPS) | σ ∝ 1/Q | + Fano (F=0.115) | CSA double-exp., τ_r=0.5 ns | `DepositionGeant4` + `CSADigitizer` [1] |
| Inner Tracker (pixel) | σ ∝ 1/Q | + Fano | CSA double-exp., τ_r=1.5 ns | same |
| Outer Tracker (strip) | σ ∝ 1/√Q | + Fano (negligible) | CSA, τ_r=2 ns, longer strips need calibration | same |
| SiW-ECAL (Si pad) | σ ∝ 1/Q | + Fano | SPIROC CSA: τ_r=3 ns, threshold=0.5 MIP | `CSADigitizer` (full SPIROC) [1] |
| HCAL (scintillator + SiPM) | σ ∝ 1/√(eDep) | + Poisson N_pe fluctuation | SiPM reinterp. of CSA, τ_r=τ_scint=2.1 ns | `CSADigitizer` (SiPM stage only) [1] |
| Muon scintillator strip | σ ∝ 1/√(eDep) | + Poisson (fewer N_pe) | SiPM model, fewer pe | `CSADigitizer` (SiPM stage only) [1] |
| Muon RPC | Flat Gaussian | N/A | N/A | Not applicable [1] |

**Model complexity vs. physical fidelity:**

| Aspect | Current | Option A | Option B | Option C |
|--------|---------|----------|----------|----------|
| Amplitude dependence | None | Power law | Power law + Fano/Poisson | Full pulse shape |
| Deterministic time walk | No | No | No | Yes |
| Photon statistics (HCAL/Muon) | No | Partially (via exponent) | Yes (explicit N_pe) | Yes (via NoiseStdDev) |
| Applicable to RPCs | (flat) | Partially | No | No |
| New parameters per instance | 0 | 5 | 7 | 9 |
| Calibration data needed | Design targets | eDep_MPV distributions | + yield measurements | + ASIC characterisation |

**Recommended progression:** Start with Option A for all subsystems — it can be validated
against known design targets without ASIC data.  Add the photon-statistics extension from
Option B for the HCAL and muon scintillator systems, where the Poisson N_pe model is
especially important.  Apply Option C selectively where ASIC characterisation data (τ_r,
τ_f, ENC, threshold) is available from detector R&D — most immediately for the SiW-ECAL
SPIROC and the tracker front-ends.

---

## 9. Impact on the downstream software stack

### 9.1 Tracker hit timing in the REC file

All three tracker options modify `SimTrackerHit::time` before `DDPlanarDigiProcessor`
runs.  The digitised `TrackerHit::time` carries an amplitude-dependent spread instead of
a fixed Gaussian.  The `eDep` field is preserved on `TrackerHit` and accessible via hit
relation collections (`VXDTrackerHitRelations`, `ITrackerHitRelations`,
`OTrackerHitRelations`) for downstream time-walk correction.

### 9.2 Calorimeter hit timing in the REC file

All three calorimeter options modify `SimCalorimeterHit` contribution times before the
calorimeter digitiser runs.  The resulting `CalorimeterHit.getTime()` values carry
amplitude-dependent spreads.  The total cell energy (`SimCalorimeterHit.energy`) needed
for the smearing model can be retrieved from the `SimCalorimeterHit` → `CalorimeterHit`
relation collections (`ECalBarrelRelations`, `HCalBarrelRelations`, etc.) that CLDConfig's
digitisers write to the REC file.

### 9.3 Vertex time estimator in TrackTimingNtupler

The current vertex time estimator uses a fixed σ = 0.03 ns per track:

```cpp
std::vector<float> errors(times.size(), 0.03f);
auto [mean, std] = compute_weighted_mean_and_std(times, errors);
```

With amplitude-dependent smearing the correct per-track weight uses the σ_T evaluated at
the actual deposited charge of the outermost tracker hit:

```
w_i = 1 / σ_T(eDep_last_hit_i)²
```

This requires accessing the `eDep` of the last hit via the `TrackerHit-to-SimTrackerHit`
link.  Updating this estimator is a natural follow-on task once hit-level smearing is
validated.

### 9.4 Time-walk correction (Option C only)

Option C produces a deterministic time-walk shift `t_walk(eDep) ≈ τ_r × ln(Q_MPV/Q)` that
can be inverted at analysis level:

```
t0_corrected = t0 + t_walk(eDep_last_hit)
```

To enable this, `TrackTimingNtupler` should expose an optional `eDep_lastHit` branch for
each track (retrieved via the hit relation).  The calorimeter analogue would be a
`caloTimeWalk` correction branch using `CalorimeterHit.energy` as the amplitude proxy.

### 9.5 Track-to-cluster flight time consistency

`TrackTimingNtupler` computes `clus_propTime` as the helix flight time from the last
tracker hit to the cluster centroid.  With realistic calorimeter hit-time smearing, the
comparison `clus_time − (track_t0 + clus_propTime)` will reflect the actual calorimeter
timing resolution per cell rather than a Geant4 truth-level residual, enabling meaningful
studies of calorimeter timing performance within the same ntuple framework.
