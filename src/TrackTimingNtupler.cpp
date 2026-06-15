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

#include "TrackTimingNtupler.h"
#include "TrackTimeUtils.h"

#include <edm4hep/Constants.h>

#include <algorithm>
#include <numeric>
#include <unordered_set>

DECLARE_COMPONENT(TrackTimingNtupler)

StatusCode TrackTimingNtupler::initialize() {
  if (Gaudi::Algorithm::initialize().isFailure())
    return StatusCode::FAILURE;

  m_ths = service("THistSvc", true);

  t_vertices = new TTree("vertices", "vertices ntuple");
  if (m_ths->regTree("/rec/vertices", t_vertices).isFailure()) {
    error() << "Couldn't register vertices tree" << endmsg;
    return StatusCode::FAILURE;
  }

  t_particles = new TTree("particles", "particles ntuple");
  if (m_ths->regTree("/rec/particles", t_particles).isFailure()) {
    error() << "Couldn't register particles tree" << endmsg;
    return StatusCode::FAILURE;
  }

  t_clusters = new TTree("clusters", "clusters ntuple");
  if (m_ths->regTree("/rec/clusters", t_clusters).isFailure()) {
    error() << "Couldn't register clusters tree" << endmsg;
    return StatusCode::FAILURE;
  }

  t_tracks = new TTree("tracks", "tracks ntuple");
  if (m_ths->regTree("/rec/tracks", t_tracks).isFailure()) {
    error() << "Couldn't register tracks tree" << endmsg;
    return StatusCode::FAILURE;
  }

  initializeTrees();

  return StatusCode::SUCCESS;
}

// Helper: retrieve the hit time for a track according to the configured timing source.
// ts2 is the AtLastHit TrackState.
static float getTrackTime(const edm4hep::Track& track, const edm4hep::TrackState& ts2,
                          const std::string& source, MsgStream& msg) {
  if (source == "trackstate") {
    if (ts2.time != 0.f)
      return ts2.time;
    // TrackState.time not populated by this fitter — fall back to last hit
    msg << MSG::DEBUG << "TrackState.time is 0 — falling back to TrackerHit time" << endmsg;
  }
  if (source == "tracker" || source == "trackstate") {
    auto hits = track.getTrackerHits();
    return hits.back().getTime();
  }
  // "calorimeter": sentinel; the actual time is filled from the cluster loop
  return -99.f;
}

void TrackTimingNtupler::operator()(const VertexColl& vtx_coll,
                                    const PartColl&   part_coll) const {
  cleanTrees();

  std::unordered_set<int> usedParticles;

  debug() << "VTX" << endmsg;

  int globalTrackIndex    = 0;
  int globalClusterIndex  = 0;
  int globalParticleIndex = 0;
  std::vector<int> particle_indices;
  std::vector<int> p_tracks;
  std::vector<int> p_clusters;

  for (const auto& v : vtx_coll) {
    debug() << " pos " << v.getPosition() << ", nparticles " << v.getParticles().size() << endmsg;

    v_x.push_back(v.getPosition().x);
    v_y.push_back(v.getPosition().y);
    v_z.push_back(v.getPosition().z);

    std::vector<float> times;
    times.reserve(10);

    for (const auto& part : v.getParticles()) {
      debug() << " - ntracks " << part.getTracks().size()
              << ", nclusters " << part.getClusters().size() << endmsg;

      for (const auto& track : part.getTracks()) {
        usedParticles.insert(part.id().index);
        debug() << "used " << part.id().index << endmsg;

        auto ts1 = *std::find_if(track.getTrackStates().begin(), track.getTrackStates().end(),
                                 [](auto ts) {
                                   return static_cast<TrackStateLocation>(ts.location) ==
                                          TrackStateLocation::AtIP;
                                 });
        auto ts2 = *std::find_if(track.getTrackStates().begin(), track.getTrackStates().end(),
                                 [](auto ts) {
                                   return static_cast<TrackStateLocation>(ts.location) ==
                                          TrackStateLocation::AtLastHit;
                                 });

        trk_D0.push_back(ts2.D0);
        trk_phi.push_back(ts2.phi);
        trk_omega.push_back(ts2.omega);
        trk_Z0.push_back(ts2.Z0);
        trk_tanLambda.push_back(ts2.tanLambda);
        trk_refPointX.push_back(ts2.referencePoint.x);
        trk_refPointY.push_back(ts2.referencePoint.y);
        trk_refPointZ.push_back(ts2.referencePoint.z);
        trk_zip.push_back(ts1.Z0);

        auto [path, deltaT] = TrackUtils::computeHelixPathAndTimeToPoint(ts2, v.getPosition());

        float time        = getTrackTime(track, ts2, m_timingSource.value(), msgStream());
        float trackTimeAtIP = time - deltaT;

        auto [pT1, p1] = TrackUtils::computeMomentum(ts1, m_Bz);
        auto [pT,  p]  = TrackUtils::computeMomentum(ts2, m_Bz);
        trk_pt.push_back(pT1);

        constexpr float m_pi = 0.13957f; // GeV/c^2
        debug() << "  - track propagated time: " << trackTimeAtIP
                << ", path " << path
                << ", momentum " << p
                << ", beta " << p / std::sqrt(p * p + m_pi * m_pi) << endmsg;

        times.emplace_back(trackTimeAtIP);
        track_time.push_back(time);
        track_t0.push_back(trackTimeAtIP);
        track_path.push_back(path);
        track_beta.push_back(p / std::sqrt(p * p + m_pi * m_pi));
        p_tracks.push_back(globalTrackIndex++);
      }

      bool propTrackToClusters = part.getTracks().size() == 1;
      std::vector<float> hits_x, hits_y, hits_z, hits_time;

      for (const auto& cl : part.getClusters()) {
        float clusTime = std::accumulate(cl.getHits().begin(), cl.getHits().end(), 0.f,
                                         [](float sum, auto hit) { return sum + hit.getTime(); });
        clusTime /= static_cast<float>(cl.getHits().size());
        debug() << "  - cluster energy " << cl.getEnergy()
                << " pos " << cl.getPosition()
                << " time: " << clusTime << endmsg;

        clus_energy.push_back(cl.getEnergy());
        clus_x.push_back(cl.getPosition().x);
        clus_y.push_back(cl.getPosition().y);
        clus_z.push_back(cl.getPosition().z);
        clus_time.push_back(clusTime);

        hits_x.clear(); hits_y.clear(); hits_z.clear(); hits_time.clear();
        for (const auto& hit : cl.getHits()) {
          hits_x.push_back(hit.getPosition().x);
          hits_y.push_back(hit.getPosition().y);
          hits_z.push_back(hit.getPosition().z);
          hits_time.push_back(hit.getTime());
        }
        clus_hits_x.push_back(hits_x);
        clus_hits_y.push_back(hits_y);
        clus_hits_z.push_back(hits_z);
        clus_hits_time.push_back(hits_time);
        p_clusters.push_back(globalClusterIndex++);

        if (propTrackToClusters) {
          const auto& track = part.getTracks()[0];
          auto ts2 = *std::find_if(track.getTrackStates().begin(), track.getTrackStates().end(),
                                   [](auto ts) {
                                     return static_cast<TrackStateLocation>(ts.location) ==
                                            TrackStateLocation::AtLastHit;
                                   });
          auto [clusPath, clusDeltaT] =
              TrackUtils::computeHelixPathAndTimeToPoint(ts2, cl.getPosition());
          clus_propTime.push_back(clusDeltaT);
          clus_propPath.push_back(clusPath);
          debug() << " track pos " << track.getTrackerHits().back().getPosition()
                  << " clus path " << clusPath << " delta time " << clusDeltaT << endmsg;
        } else {
          clus_propTime.push_back(-99.f);
          clus_propPath.push_back(-99.f);
          warning() << "TOO BAD: more than 1 track for this particle" << endmsg;
        }
      }

      part_tracks.push_back(p_tracks);
      part_clusters.push_back(p_clusters);
      p_isVertexAssociated.push_back(true);
      p_tracks.clear();
      p_clusters.clear();

      particle_indices.push_back(globalParticleIndex++);
      debug() << "-----" << endmsg;
    }

    times.shrink_to_fit();
    if (!times.empty()) {
      std::vector<float> errors(times.size(), 0.03f);
      auto [mean, std] = compute_weighted_mean_and_std(times, errors);
      info() << "VTX TIME: " << mean << " +/- " << std << endmsg;
      v_time.push_back(mean);
      v_timeErr.push_back(std);
    } else {
      warning() << "No tracks with time!" << endmsg;
      v_time.push_back(0.f);
      v_timeErr.push_back(-1.f);
    }
    v_particles.push_back(particle_indices);
    particle_indices.clear();
  }

  // Process particles not associated to any reconstructed vertex
  for (const auto& part : part_coll) {
    debug() << "checking " << part.id().index << " : "
            << (usedParticles.find(part.id().index) != usedParticles.end()) << endmsg;
    debug() << "refPoint " << part.getReferencePoint() << endmsg;

    if (usedParticles.find(part.id().index) != usedParticles.end())
      continue;

    p_isVertexAssociated.push_back(false);

    for (const auto& track : part.getTracks()) {
      auto ts1 = *std::find_if(track.getTrackStates().begin(), track.getTrackStates().end(),
                               [](auto ts) {
                                 return static_cast<TrackStateLocation>(ts.location) ==
                                        TrackStateLocation::AtIP;
                               });
      auto ts2 = *std::find_if(track.getTrackStates().begin(), track.getTrackStates().end(),
                               [](auto ts) {
                                 return static_cast<TrackStateLocation>(ts.location) ==
                                        TrackStateLocation::AtLastHit;
                               });

      trk_D0.push_back(ts2.D0);
      trk_phi.push_back(ts2.phi);
      trk_omega.push_back(ts2.omega);
      trk_Z0.push_back(ts2.Z0);
      trk_tanLambda.push_back(ts2.tanLambda);
      trk_refPointX.push_back(ts2.referencePoint.x);
      trk_refPointY.push_back(ts2.referencePoint.y);
      trk_refPointZ.push_back(ts2.referencePoint.z);
      trk_zip.push_back(ts1.Z0);

      // Propagate to the IP (0,0,0)
      auto [path, deltaT] =
          TrackUtils::computeHelixPathAndTimeToPoint(ts2, {0.f, 0.f, 0.f});

      float time        = getTrackTime(track, ts2, m_timingSource.value(), msgStream());
      float trackTimeAtIP = time - deltaT;

      auto [pT1, p1] = TrackUtils::computeMomentum(ts1, m_Bz);
      auto [pT,  p]  = TrackUtils::computeMomentum(ts2, m_Bz);
      trk_pt.push_back(pT1);

      constexpr float m_pi = 0.13957f; // GeV/c^2
      debug() << "  - track propagated time: " << trackTimeAtIP
              << ", path " << path
              << ", momentum " << p
              << ", beta " << p / std::sqrt(p * p + m_pi * m_pi) << endmsg;

      track_time.push_back(time);
      track_t0.push_back(trackTimeAtIP);
      track_path.push_back(path);
      track_beta.push_back(p / std::sqrt(p * p + m_pi * m_pi));
      p_tracks.push_back(globalTrackIndex++);
    }

    bool propTrackToClusters = part.getTracks().size() == 1;
    std::vector<float> hits_x, hits_y, hits_z, hits_time;

    for (const auto& cl : part.getClusters()) {
      float clusTime = std::accumulate(cl.getHits().begin(), cl.getHits().end(), 0.f,
                                       [](float sum, auto hit) { return sum + hit.getTime(); });
      clusTime /= static_cast<float>(cl.getHits().size());
      debug() << "  - cluster energy " << cl.getEnergy()
              << " pos " << cl.getPosition()
              << " time: " << clusTime << endmsg;

      clus_energy.push_back(cl.getEnergy());
      clus_x.push_back(cl.getPosition().x);
      clus_y.push_back(cl.getPosition().y);
      clus_z.push_back(cl.getPosition().z);
      clus_time.push_back(clusTime);

      hits_x.clear(); hits_y.clear(); hits_z.clear(); hits_time.clear();
      for (const auto& hit : cl.getHits()) {
        hits_x.push_back(hit.getPosition().x);
        hits_y.push_back(hit.getPosition().y);
        hits_z.push_back(hit.getPosition().z);
        hits_time.push_back(hit.getTime());
      }
      clus_hits_x.push_back(hits_x);
      clus_hits_y.push_back(hits_y);
      clus_hits_z.push_back(hits_z);
      clus_hits_time.push_back(hits_time);
      p_clusters.push_back(globalClusterIndex++);

      if (propTrackToClusters) {
        const auto& track = part.getTracks()[0];
        auto ts2 = *std::find_if(track.getTrackStates().begin(), track.getTrackStates().end(),
                                 [](auto ts) {
                                   return static_cast<TrackStateLocation>(ts.location) ==
                                          TrackStateLocation::AtLastHit;
                                 });
        auto [clusPath, clusDeltaT] =
            TrackUtils::computeHelixPathAndTimeToPoint(ts2, cl.getPosition());
        clus_propTime.push_back(clusDeltaT);
        clus_propPath.push_back(clusPath);
        debug() << " track pos " << track.getTrackerHits().back().getPosition()
                << " clus path " << clusPath << " delta time " << clusDeltaT << endmsg;
      } else {
        clus_propTime.push_back(-99.f);
        clus_propPath.push_back(-99.f);
        warning() << "TOO BAD: 0 or more than 1 track for this particle" << endmsg;
      }
    }

    part_tracks.push_back(p_tracks);
    part_clusters.push_back(p_clusters);
    p_tracks.clear();
    p_clusters.clear();

    particle_indices.push_back(globalParticleIndex++);
    debug() << "-----" << endmsg;
  }

  t_vertices->Fill();
  t_particles->Fill();
  t_tracks->Fill();
  t_clusters->Fill();
}

void TrackTimingNtupler::initializeTrees() {
  // --- Vertex tree ---
  t_vertices->Branch("x",        &v_x);
  t_vertices->Branch("y",        &v_y);
  t_vertices->Branch("z",        &v_z);
  t_vertices->Branch("time",     &v_time);
  t_vertices->Branch("timeErr",  &v_timeErr);
  t_vertices->Branch("particles",&v_particles);

  // --- Particles tree ---
  t_particles->Branch("tracks",    &part_tracks);
  t_particles->Branch("clusters",  &part_clusters);
  t_particles->Branch("hasVertex", &p_isVertexAssociated);

  // --- Tracks tree ---
  t_tracks->Branch("time",          &track_time);
  t_tracks->Branch("t0",            &track_t0);
  t_tracks->Branch("path",          &track_path);
  t_tracks->Branch("beta",          &track_beta);
  t_tracks->Branch("trk_D0",        &trk_D0);
  t_tracks->Branch("trk_phi",       &trk_phi);
  t_tracks->Branch("trk_omega",     &trk_omega);
  t_tracks->Branch("trk_Z0",        &trk_Z0);
  t_tracks->Branch("trk_tanLambda", &trk_tanLambda);
  t_tracks->Branch("trk_refPointX", &trk_refPointX);
  t_tracks->Branch("trk_refPointY", &trk_refPointY);
  t_tracks->Branch("trk_refPointZ", &trk_refPointZ);
  t_tracks->Branch("zip",           &trk_zip);
  t_tracks->Branch("pt",            &trk_pt);

  // --- Clusters tree ---
  t_clusters->Branch("energy",    &clus_energy);
  t_clusters->Branch("x",         &clus_x);
  t_clusters->Branch("y",         &clus_y);
  t_clusters->Branch("z",         &clus_z);
  t_clusters->Branch("time",      &clus_time);
  t_clusters->Branch("propTime",  &clus_propTime);
  t_clusters->Branch("propPath",  &clus_propPath);
  t_clusters->Branch("hits_x",    &clus_hits_x);
  t_clusters->Branch("hits_y",    &clus_hits_y);
  t_clusters->Branch("hits_z",    &clus_hits_z);
  t_clusters->Branch("hits_time", &clus_hits_time);
}

void TrackTimingNtupler::cleanTrees() const {
  v_x.clear();
  v_y.clear();
  v_z.clear();
  v_time.clear();
  v_timeErr.clear();
  v_particles.clear();

  part_tracks.clear();
  part_clusters.clear();
  p_isVertexAssociated.clear();

  track_time.clear();
  track_t0.clear();
  track_path.clear();
  track_beta.clear();
  trk_D0.clear();
  trk_phi.clear();
  trk_omega.clear();
  trk_Z0.clear();
  trk_tanLambda.clear();
  trk_refPointX.clear();
  trk_refPointY.clear();
  trk_refPointZ.clear();
  trk_zip.clear();
  trk_pt.clear();

  clus_energy.clear();
  clus_x.clear();
  clus_y.clear();
  clus_z.clear();
  clus_time.clear();
  clus_propTime.clear();
  clus_propPath.clear();
  clus_hits_x.clear();
  clus_hits_y.clear();
  clus_hits_z.clear();
  clus_hits_time.clear();
}

StatusCode TrackTimingNtupler::finalize() {
  if (Gaudi::Algorithm::finalize().isFailure())
    return StatusCode::FAILURE;
  return StatusCode::SUCCESS;
}
