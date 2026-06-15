"""
Analysis steering: run TrackTimingNtupler on a CLD REC file to produce timing ntuples.

Requires:
    source /cvmfs/sw-nightlies.hsf.org/key4hep/setup.sh
    export LD_LIBRARY_PATH=<path-to-install>/lib:$LD_LIBRARY_PATH  (after cmake install)

Usage:
    k4run python/analysis/analysis_steering.py \\
          --IOSvc.Input wzp6_ee_mumuH_ecm240_CLD_REC.edm4hep.root

Output:
    cld_timing_output.root  — four TTrees: vertices, particles, tracks, clusters
"""

from Gaudi.Configuration import WARNING
from Configurables import THistSvc
from k4FWCore import ApplicationMgr, IOSvc

# Gaudi's THistSvc manages ROOT file I/O for histograms and TTrees.
THistSvc().Output = ["rec DATAFILE='cld_timing_output.root' TYP='ROOT' OPT='RECREATE'"]
THistSvc().OutputLevel = WARNING
THistSvc().AutoSave    = True
THistSvc().AutoFlush   = True

# TrackTimingNtupler is instantiated by name; the plugin library is loaded via
# LD_LIBRARY_PATH=install/lib (libCLDTimingPlugin.so).
from Configurables import TrackTimingNtupler

ntupler = TrackTimingNtupler(
    "TrackTimingNtupler",
    # Input collection names as written by CLDConfig's reconstruction
    VertexColl    = ["PandoraStartVertices"],
    RecoParticles = ["PandoraPFOs"],
    # Timing configuration
    TimingSource  = "tracker",   # 'tracker' | 'trackstate' | 'calorimeter'
    MagneticField = 2.0,         # Tesla — CLD solenoid
    OutputLevel   = WARNING,
)

ApplicationMgr(
    TopAlg = [ntupler],
    EvtSel = "NONE",
    EvtMax = -1,
    ExtSvc = [THistSvc(), IOSvc()],
)
