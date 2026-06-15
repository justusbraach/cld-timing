"""
Simulation steering file for FCC-ee CLD full-sim with hit-time information.

Usage:
    ddsim --steeringFile python/sim/ddsim_steering.py -N 100

Requires the key4hep stack to be sourced:
    source /cvmfs/sw-nightlies.hsf.org/key4hep/setup.sh
"""

import os
from DDSim.Helper import OutputConfig as _oc_module
from DDSim.DD4hepSimulation import DD4hepSimulation

# Workaround for cppyy Python 3.13 regression: _configureEDM4HEP sets RunHeader (a
# std::map<string,string> property) from a Python dict, which cppyy can no longer
# auto-convert.  Patch the method to skip the RunHeader/EventParameters assignments
# (they are provenance metadata only — skipping them does not affect simulation output).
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

SIM = DD4hepSimulation()

# CLD o2_v07 geometry provided by k4geo via the key4hep stack.
# os.path.expandvars is required because ddsim does not expand shell variables.
SIM.compactFile = os.path.expandvars("$K4GEO/FCCee/CLD/compact/CLD_o2_v07/CLD_o2_v07.xml")
SIM.outputFile  = "wzp6_ee_mumuH_ecm240_CLD_SIM.root"
SIM.inputFiles  = ["wzp6_ee_mumuH_ecm240_GEN.stdhep"]
SIM.numberOfEvents = 100

# Geant4TrackerWeightedAction stores the energy-weighted average time of all
# Geant4 sub-steps within a sensitive volume as SimTrackerHit::time.
# This is the CLDConfig default — stated here explicitly for reproducibility.
SIM.action.tracker = "Geant4TrackerWeightedAction"

# No bunch-crossing time spread; timing uncertainty comes from detector resolution
# applied at the digitisation stage (TrackingDigi_withTiming.py).
SIM.vertexSigma  = [0.0, 0.0, 0.0, 0.0]
SIM.vertexOffset = [0.0, 0.0, 0.0, 0.0]

# 1 keV minimum energy deposit on tracker hits (CLDConfig default)
SIM.filter.tracker = "edep1kev"
