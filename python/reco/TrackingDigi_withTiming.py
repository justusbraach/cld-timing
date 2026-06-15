"""
Tracking digitisation with time smearing for all six CLD tracker subdetectors.

This file re-declares the six DDPlanarDigiProcessor instances from CLDConfig's
TrackingDigi.py, adding the timing parameters:
  - ResolutionT          : Gaussian time smearing [ns]
  - UseTimeWindow        : reject hits outside the time window
  - TimeWindowMin/Max    : acceptance window [ns]
  - CorrectTimesForPropagation : subtract light-travel time from IP so that
                                 TrackerHit::time represents the emission time

The spatial parameters (ResolutionU/V, collection names) are taken from the
CLDConfig defaults for CLD_o2_v07.

Include this file in reco_steering.py after loading CLDReconstruction.py to
override the default (no-timing) digitisers.
"""

from Configurables import MarlinProcessorWrapper

# ---------- Vertex Barrel ----------
VXDBarrelDigitiser = MarlinProcessorWrapper("VXDBarrelDigitiser")
VXDBarrelDigitiser.ProcessorType = "DDPlanarDigiProcessor"
VXDBarrelDigitiser.Parameters = {
    "SubDetectorName"            : ["VertexBarrel"],
    "IsStrip"                    : ["false"],
    "ResolutionU"                : ["0.003"],   # mm
    "ResolutionV"                : ["0.003"],   # mm
    "SimTrackHitCollectionName"  : ["VertexBarrelCollection"],
    "TrackerHitCollectionName"   : ["VXDTrackerHits"],
    "SimTrkHitRelCollection"     : ["VXDTrackerHitRelations"],
    "ResolutionT"                : ["0.03"],    # ns — 30 ps
    "UseTimeWindow"              : ["true"],
    "TimeWindowMin"              : ["-0.09"],   # ns
    "TimeWindowMax"              : ["0.09"],    # ns
    "CorrectTimesForPropagation" : ["true"],
}

# ---------- Vertex Endcap ----------
VXDEndcapDigitiser = MarlinProcessorWrapper("VXDEndcapDigitiser")
VXDEndcapDigitiser.ProcessorType = "DDPlanarDigiProcessor"
VXDEndcapDigitiser.Parameters = {
    "SubDetectorName"            : ["VertexEndcap"],
    "IsStrip"                    : ["false"],
    "ResolutionU"                : ["0.003"],   # mm
    "ResolutionV"                : ["0.003"],   # mm
    "SimTrackHitCollectionName"  : ["VertexEndcapCollection"],
    "TrackerHitCollectionName"   : ["VXDEndcapTrackerHits"],
    "SimTrkHitRelCollection"     : ["VXDEndcapTrackerHitRelations"],
    "ResolutionT"                : ["0.03"],    # ns — 30 ps
    "UseTimeWindow"              : ["true"],
    "TimeWindowMin"              : ["-0.09"],   # ns
    "TimeWindowMax"              : ["0.09"],    # ns
    "CorrectTimesForPropagation" : ["true"],
}

# ---------- Inner Tracker Barrel ----------
InnerPlanarDigiProcessor = MarlinProcessorWrapper("InnerPlanarDigiProcessor")
InnerPlanarDigiProcessor.ProcessorType = "DDPlanarDigiProcessor"
InnerPlanarDigiProcessor.Parameters = {
    "SubDetectorName"            : ["InnerTrackerBarrel"],
    "IsStrip"                    : ["false"],
    "ResolutionU"                : ["0.007"],   # mm
    "ResolutionV"                : ["0.007"],   # mm
    "SimTrackHitCollectionName"  : ["InnerTrackerBarrelCollection"],
    "TrackerHitCollectionName"   : ["ITrackerHits"],
    "SimTrkHitRelCollection"     : ["ITrackerHitRelations"],
    "ResolutionT"                : ["0.06"],    # ns — 60 ps
    "UseTimeWindow"              : ["true"],
    "TimeWindowMin"              : ["-0.18"],   # ns (3 sigma)
    "TimeWindowMax"              : ["0.18"],    # ns
    "CorrectTimesForPropagation" : ["true"],
}

# ---------- Inner Tracker Endcap ----------
InnerEndcapPlanarDigiProcessor = MarlinProcessorWrapper("InnerEndcapPlanarDigiProcessor")
InnerEndcapPlanarDigiProcessor.ProcessorType = "DDPlanarDigiProcessor"
InnerEndcapPlanarDigiProcessor.Parameters = {
    "SubDetectorName"            : ["InnerTrackerEndcap"],
    "IsStrip"                    : ["false"],
    "ResolutionU"                : ["0.007"],   # mm
    "ResolutionV"                : ["0.007"],   # mm
    "SimTrackHitCollectionName"  : ["InnerTrackerEndcapCollection"],
    "TrackerHitCollectionName"   : ["ITrackerEndcapHits"],
    "SimTrkHitRelCollection"     : ["ITrackerEndcapHitRelations"],
    "ResolutionT"                : ["0.06"],    # ns — 60 ps
    "UseTimeWindow"              : ["true"],
    "TimeWindowMin"              : ["-0.18"],   # ns
    "TimeWindowMax"              : ["0.18"],    # ns
    "CorrectTimesForPropagation" : ["true"],
}

# ---------- Outer Tracker Barrel ----------
OuterPlanarDigiProcessor = MarlinProcessorWrapper("OuterPlanarDigiProcessor")
OuterPlanarDigiProcessor.ProcessorType = "DDPlanarDigiProcessor"
OuterPlanarDigiProcessor.Parameters = {
    "SubDetectorName"            : ["OuterTrackerBarrel"],
    "IsStrip"                    : ["true"],
    "ResolutionU"                : ["0.007"],   # mm
    "ResolutionV"                : ["0.090"],   # mm (strip pitch / sqrt(12))
    "SimTrackHitCollectionName"  : ["OuterTrackerBarrelCollection"],
    "TrackerHitCollectionName"   : ["OTrackerHits"],
    "SimTrkHitRelCollection"     : ["OTrackerHitRelations"],
    "ResolutionT"                : ["0.1"],     # ns — 100 ps
    "UseTimeWindow"              : ["true"],
    "TimeWindowMin"              : ["-0.3"],    # ns
    "TimeWindowMax"              : ["0.3"],     # ns
    "CorrectTimesForPropagation" : ["true"],
}

# ---------- Outer Tracker Endcap ----------
OuterEndcapPlanarDigiProcessor = MarlinProcessorWrapper("OuterEndcapPlanarDigiProcessor")
OuterEndcapPlanarDigiProcessor.ProcessorType = "DDPlanarDigiProcessor"
OuterEndcapPlanarDigiProcessor.Parameters = {
    "SubDetectorName"            : ["OuterTrackerEndcap"],
    "IsStrip"                    : ["true"],
    "ResolutionU"                : ["0.007"],   # mm
    "ResolutionV"                : ["0.090"],   # mm
    "SimTrackHitCollectionName"  : ["OuterTrackerEndcapCollection"],
    "TrackerHitCollectionName"   : ["OTrackerEndcapHits"],
    "SimTrkHitRelCollection"     : ["OTrackerEndcapHitRelations"],
    "ResolutionT"                : ["0.1"],     # ns — 100 ps
    "UseTimeWindow"              : ["true"],
    "TimeWindowMin"              : ["-0.3"],    # ns
    "TimeWindowMax"              : ["0.3"],     # ns
    "CorrectTimesForPropagation" : ["true"],
}
