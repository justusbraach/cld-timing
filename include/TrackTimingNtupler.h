/*
 * Copyright (c) 2020-2024 Key4hep-Project.
 *
 * This file is part of Key4hep.
 * See https://key4hep.github.io/key4hep-doc/ for further info.
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */
#ifndef TRACK_TIMING_NTUPLER_H
#define TRACK_TIMING_NTUPLER_H

#include "Gaudi/Property.h"
#include "GaudiKernel/ITHistSvc.h"
#include "k4FWCore/Consumer.h"

#include <edm4hep/EventHeaderCollection.h>
#include <edm4hep/ReconstructedParticleCollection.h>
#include <edm4hep/VertexCollection.h>

#include "TH1F.h"
#include "TTree.h"

#include <string>
#include <unordered_set>
#include <vector>

using VertexColl = edm4hep::VertexCollection;
using PartColl   = edm4hep::ReconstructedParticleCollection;

struct TrackTimingNtupler final
    : k4FWCore::Consumer<void(const VertexColl& vtx_coll, const PartColl& part_coll)> {

  TrackTimingNtupler(const std::string& name, ISvcLocator* svcLoc)
      : Consumer(name, svcLoc,
                 {KeyValues("VertexColl", {"PrimaryVertices"}),
                  KeyValues("RecoParticles", {"PandoraPFOs"})}) {}

  StatusCode initialize() override;
  void       initializeTrees();
  void       cleanTrees() const;
  StatusCode finalize() override;

  void operator()(const VertexColl& vtx_coll, const PartColl& part_coll) const override;

private:
  SmartIF<ITHistSvc> m_ths; ///< THistogram service

  Gaudi::Property<float> m_Bz{this, "MagneticField", 2.0f,
      "Solenoidal B field in Tesla — used for pT/beta calculation"};
  Gaudi::Property<std::string> m_timingSource{this, "TimingSource", "tracker",
      "Timing source for IP propagation: 'tracker' | 'trackstate' | 'calorimeter'"};

  mutable std::vector<float> v_x;
  mutable std::vector<float> v_y;
  mutable std::vector<float> v_z;
  mutable std::vector<float> v_time;
  mutable std::vector<float> v_timeErr;
  mutable std::vector<std::vector<int>> v_particles;

  mutable std::vector<std::vector<int>> part_tracks;
  mutable std::vector<std::vector<int>> part_clusters;
  mutable std::vector<bool>             p_isVertexAssociated;

  mutable std::vector<float> track_time;
  mutable std::vector<float> track_t0;
  mutable std::vector<float> track_path;
  mutable std::vector<float> track_beta;
  mutable std::vector<float> trk_D0;
  mutable std::vector<float> trk_phi;
  mutable std::vector<float> trk_omega;
  mutable std::vector<float> trk_Z0;
  mutable std::vector<float> trk_tanLambda;
  mutable std::vector<float> trk_refPointX;
  mutable std::vector<float> trk_refPointY;
  mutable std::vector<float> trk_refPointZ;
  mutable std::vector<float> trk_zip;
  mutable std::vector<float> trk_pt;

  mutable std::vector<float> clus_energy;
  mutable std::vector<float> clus_x;
  mutable std::vector<float> clus_y;
  mutable std::vector<float> clus_z;
  mutable std::vector<float> clus_time;
  mutable std::vector<float> clus_propTime;
  mutable std::vector<float> clus_propPath;
  mutable std::vector<std::vector<float>> clus_hits_x;
  mutable std::vector<std::vector<float>> clus_hits_y;
  mutable std::vector<std::vector<float>> clus_hits_z;
  mutable std::vector<std::vector<float>> clus_hits_time;

  mutable TTree* t_vertices  = nullptr;
  mutable TTree* t_particles = nullptr;
  mutable TTree* t_tracks    = nullptr;
  mutable TTree* t_clusters  = nullptr;
};

#endif // TRACK_TIMING_NTUPLER_H
