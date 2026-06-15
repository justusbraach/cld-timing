"""
Full CLD reconstruction with timing-enabled tracker digitisation.

Delegates all reconstruction logic to CLDConfig and then overrides the six
DDPlanarDigiProcessor instances with timing-aware versions.

Requires:
    source /cvmfs/sw-nightlies.hsf.org/key4hep/setup.sh
    git clone https://github.com/key4hep/CLDConfig.git   (in the repo root)

Usage:
    k4run python/reco/reco_steering.py \\
          --inputFiles /abs/path/to/SIM.root \\
          --outputBasename /abs/path/to/wzp6_ee_mumuH_ecm240_CLD \\
          --num-events -1

Inspect output:
    podio-dump /abs/path/to/wzp6_ee_mumuH_ecm240_CLD_REC.edm4hep.root
"""

import sys
import os

# All paths are computed relative to this file so the script can be called
# from any working directory (CLDConfig requires cwd == CLDConfig/CLDConfig
# for Pandora XML file resolution, so we chdir there before exec'ing it).
_this_dir = os.path.dirname(os.path.abspath(__file__))
_repo_root = os.path.dirname(os.path.dirname(_this_dir))
_cld_dir   = os.path.join(_repo_root, "CLDConfig", "CLDConfig")

if not os.path.isdir(_cld_dir):
    raise RuntimeError(
        f"CLDConfig not found at {_cld_dir!r}. "
        "Clone it first: git clone https://github.com/key4hep/CLDConfig.git"
    )

# Make CLDConfig's internal Python imports resolvable.
sys.path.insert(0, _cld_dir)

# CLDConfig's PandoraPFA XML files are referenced relative to CLDConfig/CLDConfig/,
# so we must change into that directory before exec'ing CLDReconstruction.py.
os.chdir(_cld_dir)

# Run the standard CLD reconstruction (pattern recognition, KalmanFitter,
# PandoraPFA, etc.).  __file__ is set explicitly so that CLDReconstruction.py
# resolves its own sub-module paths (Overlay/, Tracking/, etc.) relative to
# itself, not relative to this file.
_cld_reco_file = os.path.join(_cld_dir, "CLDReconstruction.py")
exec(compile(open(_cld_reco_file).read(), _cld_reco_file, "exec"),
     {**globals(), "__file__": _cld_reco_file})

# Override the tracking digitisers with timing-enabled versions.
# The six MarlinProcessorWrapper instances defined here replace the defaults
# because CLDConfig re-uses the same processor names.
exec(open(os.path.join(_this_dir, "TrackingDigi_withTiming.py")).read())
