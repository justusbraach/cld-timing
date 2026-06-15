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
#pragma once

#include <edm4hep/TrackState.h>
#include <edm4hep/Vector3f.h>
#include <utility>
#include <vector>

// Speed of light [mm/ns]
constexpr float C_MM_PER_NS = 299.792458f;

enum class TrackStateLocation : int {
  AtOther = 0,
  AtIP = 1,
  AtFirstHit = 2,
  AtLastHit = 3,
  AtCalorimeter = 4,
  AtVertex = 5,
  LastLocation = AtVertex
};

namespace TrackUtils {

// Path length [mm] and time of flight [ns] between two TrackStates on the same helix.
std::pair<float, float> computeHelixPathAndTime(const edm4hep::TrackState& ts1,
                                                const edm4hep::TrackState& ts2,
                                                float beta = 1.0f);

// Path length [mm] and time of flight [ns] from a TrackState to an arbitrary 3D point.
std::pair<float, float> computeHelixPathAndTimeToPoint(const edm4hep::TrackState& ts,
                                                       const edm4hep::Vector3f& target,
                                                       float beta = 1.0f);

// Transverse momentum [GeV/c] and total momentum [GeV/c] from a TrackState.
// Bz is the solenoidal field in Tesla.
std::pair<float, float> computeMomentum(const edm4hep::TrackState& ts, float Bz = 2.0f);

} // namespace TrackUtils

// Arithmetic mean and standard deviation of a sample.
std::pair<float, float> compute_mean_and_std(std::vector<float> v);

// Inverse-variance weighted mean and its uncertainty.
std::pair<float, float> compute_weighted_mean_and_std(const std::vector<float>& v,
                                                      const std::vector<float>& sigma);
