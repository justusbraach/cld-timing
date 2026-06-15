# Workarounds and Fixes

This file documents every non-obvious workaround applied to make the
`cld-timing` chain run against the key4hep nightly stack (verified on
2026-06-15, present in all releases through at least that date).

---

## Fix 1 — ddsim does not expand shell variables in `SIM.compactFile`

**Affected file:** `python/sim/ddsim_steering.py`

**Symptom:**
```
ERROR: The compactfile '$K4GEO/FCCee/CLD/compact/CLD_o2_v07/CLD_o2_v07.xml' does not exist
```

**Root cause:**  
ddsim reads `SIM.compactFile` as a plain Python string and passes it verbatim
to DD4hep.  It does not call `os.path.expandvars` or equivalent, so the
`$K4GEO` shell variable is never resolved.

**Fix:**
```python
import os
SIM.compactFile = os.path.expandvars("$K4GEO/FCCee/CLD/compact/CLD_o2_v07/CLD_o2_v07.xml")
```

---

## Fix 2 — cppyy Python 3.13 regression: dict → `std::map` auto-conversion removed

**Affected file:** `python/sim/ddsim_steering.py`

**Symptom:** ddsim exits with code 1, no SIM output file is produced, and no
event-processing messages appear. The crash is buried in the startup output:

```
File ".../DDSim/Helper/OutputConfig.py", line 166, in _configureEDM4HEP
    e4Out.RunHeader = dds.meta.addParametersToRunHeader(dds)
cppyy.gbl.dd4hep.unrelated_value_error: ...
    The type std::map<std::string, std::string> cannot be converted:
    Data conversion of {'steeringFile': '...', ...} to type 'std::map<...>'
    is not defined.
```

**Root cause:**  
`Meta.addParametersToRunHeader()` (in `DDSim/Helper/Meta.py`) returns a plain
Python `dict` containing all ddsim steering parameters.  The line
`e4Out.RunHeader = <dict>` triggers a cppyy property setter that expects a
`std::map<string,string>`.  In Python 3.13, cppyy no longer performs implicit
dict → `std::map` conversion.

The consequence is subtle: the exception is thrown inside
`_configureEDM4HEP`, but because the Geant4 kernel construction has already
progressed past the point where action-slot registration messages are printed,
ddsim appears to "succeed" from the logging perspective while in reality the
EDM4HEP output plugin was never properly registered.  The Geant4 run exits
immediately with code 0 (all 10 events "processed" in 0 seconds) and no
output file is written.

**Attempts that did NOT work:**

1. Returning a `cppyy.gbl.std.map["std::string","std::string"]` from a
   patched `addParametersToRunHeader` — cppyy's `setProperty` still rejects
   the C++ map object because it expects a serialised string representation,
   not the map type itself.

2. Using an older key4hep release (stable 2026-04-08, nightlies 2026-06-13) —
   all use the same dd4hep build (`7693cca_develop`) compiled against Python
   3.13 and exhibit the same failure.

**Fix:**  
Monkey-patch `OutputConfig._configureEDM4HEP` to skip the `RunHeader` and
`EventParameters` assignments entirely.  These fields store provenance
metadata (steering file content, command line, date) in the output ROOT file
header — they have no effect on the physics content of the simulation.

```python
from DDSim.Helper import OutputConfig as _oc_module

_orig_configureEDM4HEP = _oc_module.OutputConfig._configureEDM4HEP

def _patched_configureEDM4HEP(self, dds, geant4):
    import logging
    logger = logging.getLogger("DDSim.Helper.OutputConfig")
    logger.info("++++ Setting up EDM4hep %s Output ++++",
                "RNTuple" if self.useRNTuple else "ROOT::TTree")
    e4Out = geant4.setupEDM4hepOutput("EDM4hepOutput", dds.outputFile)
    e4Out.RNTuple = self.useRNTuple
    # RunHeader / EventParameters skipped: cppyy dict→map conversion broken on Python 3.13
    e4Out.RunNumberOffset = dds.meta.runNumberOffset if dds.meta.runNumberOffset > 0 else 0
    e4Out.EventNumberOffset = dds.meta.eventNumberOffset if dds.meta.eventNumberOffset > 0 else 0

_oc_module.OutputConfig._configureEDM4HEP = _patched_configureEDM4HEP
```

This patch must be applied **before** `DD4hepSimulation()` is instantiated,
because `outputConfig` is created in `__init__`.

---

## Fix 3 — `exec(open(...).read())` does not set `__file__` for the executed code

**Affected file:** `python/reco/reco_steering.py`

**Symptom:**
```
FileNotFoundError: No such file: '/eos/home-j/jbraach/Software/cld-timing/python/reco/Overlay/Overlay.py'
```

**Root cause:**  
`CLDReconstruction.py` opens its own sub-modules using:
```python
base_dir = os.path.dirname(__file__)
sequenceLoader.load("Overlay/Overlay")   # resolves to base_dir/Overlay/Overlay.py
```
When the file is loaded via `exec(open("CLDConfig/CLDConfig/CLDReconstruction.py").read())`,
Python's `__file__` variable inside the exec'd code refers to the *calling*
file (`python/reco/reco_steering.py`), not to `CLDReconstruction.py`.  So
`base_dir` resolves to `python/reco/` instead of `CLDConfig/CLDConfig/`, and
all sub-module lookups fail.

**Fix:**  
Compute the absolute path of `CLDReconstruction.py` and pass it as `__file__`
in the exec's global namespace:
```python
_cld_reco_file = os.path.join(_cld_dir, "CLDReconstruction.py")
exec(compile(open(_cld_reco_file).read(), _cld_reco_file, "exec"),
     {**globals(), "__file__": _cld_reco_file})
```
Using `compile(..., filename, "exec")` also makes tracebacks point to the
correct file and line numbers.

---

## Fix 4 — CLDConfig's PandoraPFA requires `cwd == CLDConfig/CLDConfig`

**Affected file:** `python/reco/reco_steering.py`

**Symptom:**
```
Running Pandora is only possible when k4run is called from the directory:
/eos/home-j/jbraach/Software/cld-timing/CLDConfig/CLDConfig
```

**Root cause:**  
CLDConfig's `CLDReconstruction.py` references PandoraPFA XML configuration
files via relative paths.  It contains a runtime check that raises an error
if the working directory is not `CLDConfig/CLDConfig/`.

**Fix:**  
Change into the CLDConfig directory before exec'ing `CLDReconstruction.py`,
using `__file__`-relative path resolution so the script works from any cwd:
```python
_this_dir  = os.path.dirname(os.path.abspath(__file__))
_repo_root = os.path.dirname(os.path.dirname(_this_dir))
_cld_dir   = os.path.join(_repo_root, "CLDConfig", "CLDConfig")
os.chdir(_cld_dir)
```

**Consequence:** all input/output paths passed to k4run must be **absolute**
when running the reconstruction step, because the working directory is changed
inside the steering script before any I/O is configured.

---

## Fix 5 — CLDConfig's `MyTrackChecker` crashes on events with 0 tracks

**Affected step:** reconstruction (`k4run python/reco/reco_steering.py`)

**Symptom:**
```
MyTrackChecker       FATAL Standard std::exception is caught in sysExecute
MyTrackChecker       ERROR vector::_M_range_check: __n (which is 0) >= this->size() (which is 0)
EventLoopMgr         FATAL .executeEvent(): Standard std::exception thrown
...
ApplicationMgr       ERROR Application Manager Terminated with error code 6
```

**Root cause:**  
CLDConfig's track quality checker (`MyTrackChecker`) accesses element 0 of
the track list without checking whether any tracks were reconstructed.  For
events where ConformalTracking finds 0 tracks (can occur in low-multiplicity
events or events where all tracks fail quality cuts), the access is
out-of-range and the algorithm aborts.  This is a bug in CLDConfig.

**Impact:**  
The job terminates at the offending event.  All events processed *before* the
crash are written to the output EDM4HEP file and are fully usable.

**Workaround:**  
No patch is applied here (it would require modifying CLDConfig).  Accept
early termination; the REC file is valid up to the point of the crash.  For
production running, the crash can be avoided by filtering events with at least
one reconstructed track, or by disabling `MyTrackChecker` in a local copy of
CLDConfig.

---

## Fix 6 — k4FWCore blocks `ApplicationMgr` and `IOSvc` imports from `Configurables`

**Affected file:** `python/analysis/analysis_steering.py`

**Symptom:**
```
ImportError: Importing ApplicationMgr or IOSvc from Configurables is not allowed.
```

**Root cause:**  
Newer k4FWCore (`k4run`) explicitly checks the steering file for
`from Configurables import ApplicationMgr` or
`from Configurables import IOSvc` and raises `ImportError` before the file
is executed.  This restriction was introduced to enforce the new Gaudi
configuration model, where the framework-level objects must come from
`k4FWCore` directly.

**Fix:**
```python
# Wrong (blocked):
from Configurables import ApplicationMgr, IOSvc

# Correct:
from k4FWCore import ApplicationMgr, IOSvc
```

`THistSvc` and algorithm configurables (`TrackTimingNtupler`) continue to be
imported from `Configurables` — only `ApplicationMgr` and `IOSvc` are
restricted.

---

## Fix 7 — `WARNING` output-level constant not in scope

**Affected file:** `python/analysis/analysis_steering.py`

**Symptom:**
```
NameError: name 'WARNING' is not defined
```

**Root cause:**  
The integer constant `WARNING = 4` (Gaudi's message-level enum) used to be
available as a bare name in k4run steering files via implicit import from
`GaudiConf`.  `GaudiConf` no longer exists as a module in the current Gaudi
version, and no implicit injection happens.

**Fix:**
```python
from Gaudi.Configuration import WARNING
```

The full set of output-level constants (`DEBUG`, `INFO`, `WARNING`, `ERROR`,
`FATAL`) lives in `Gaudi.Configuration` in modern Gaudi.

---

## Fix 8 — `GaudiConf.IOSvc` does not exist

**Affected file:** `python/analysis/analysis_steering.py`

**Symptom:**
```
ModuleNotFoundError: No module named 'GaudiConf'
```

**Root cause:**  
`GaudiConf` was the legacy Gaudi configuration module.  It has been removed.
`IOSvc` now lives in `k4FWCore`.

**Fix:**  
See Fix 6 — `from k4FWCore import IOSvc` covers both issues simultaneously.

---

## Fix 9 — `--inputFiles` is not a recognised k4run flag for standalone analysis jobs

**Affected file:** `python/analysis/analysis_steering.py`

**Symptom:**
```
k4run: error: unrecognized arguments: --inputFiles /path/to/REC.edm4hep.root
```

**Root cause:**  
The `--inputFiles` argument is registered by CLDConfig's argument-parsing
block (`from k4FWCore.parseArgs import parser` in `CLDReconstruction.py`).
It is not a built-in k4run flag.  Standalone steering files that do not
exec CLDReconstruction.py therefore do not have it.

In the current k4FWCore, `IOSvc` exposes its input-file list as the CLI flag
`--IOSvc.Input` (also aliased as `--Input.IOSvc`).

**Fix:**
```bash
# Wrong:
k4run python/analysis/analysis_steering.py --inputFiles /path/to/REC.root

# Correct:
k4run python/analysis/analysis_steering.py --IOSvc.Input /path/to/REC.root
```

---

## Fix 10 — `TrackTimingNtupler` configurable not found without PYTHONPATH

**Affected file:** `python/analysis/analysis_steering.py`

**Symptom:**
```
[k4run - WARNING] ConfigurableDb.getConfigurable: Module cld-timing.CLDTimingPluginConf
not found (needed for configurable TrackTimingNtupler)
...
TypeError: 'NoneType' object is not callable
```

**Root cause:**  
The CMake build generates a Gaudi Python configurables module at
`install/python/cld-timing/CLDTimingPluginConf.py`.  Gaudi's
`ConfigurableDb` searches `PYTHONPATH` to find it.  Without the install
tree in `PYTHONPATH`, `from Configurables import TrackTimingNtupler` returns
`None`.

**Fix:**
```bash
export PYTHONPATH=$REPO/install/python:$PYTHONPATH
```

This must be set in the same shell as `LD_LIBRARY_PATH` before running
`k4run`.
