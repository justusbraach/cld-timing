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

#include "TrackTimeUtils.h"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace TrackUtils {

std::pair<float, float> computeHelixPathAndTime(const edm4hep::TrackState& ts1,
                                                const edm4hep::TrackState& ts2,
                                                float beta) {
  float pathLength = 0.f;
  float deltaTime  = 0.f;

  if (std::fabs(ts1.omega) < 1e-9f) {
    float dx = ts2.referencePoint.x - ts1.referencePoint.x;
    float dy = ts2.referencePoint.y - ts1.referencePoint.y;
    float dz = ts2.referencePoint.z - ts1.referencePoint.z;
    pathLength = std::sqrt(dx * dx + dy * dy + dz * dz);
    deltaTime  = pathLength / (beta * C_MM_PER_NS);
    return {pathLength, deltaTime};
  }

  const float D0   = ts1.D0;
  const float phi0 = ts1.phi;
  const float omega = ts1.omega;
  const float tanL  = ts1.tanLambda;
  const float R     = 1.0f / std::fabs(omega);

  const float xc = ts1.referencePoint.x + (D0 + R) * std::sin(phi0);
  const float yc = ts1.referencePoint.y - (D0 + R) * std::cos(phi0);

  const float phi1 = std::atan2(ts1.referencePoint.y - yc, ts1.referencePoint.x - xc);
  const float phi2 = std::atan2(ts2.referencePoint.y - yc, ts2.referencePoint.x - xc);

  float dphi = phi2 - phi1;
  if (dphi >  M_PI) dphi -= 2.0f * M_PI;
  if (dphi < -M_PI) dphi += 2.0f * M_PI;

  pathLength = std::fabs(dphi / omega) * std::sqrt(1.0f + tanL * tanL);
  deltaTime  = pathLength / (beta * C_MM_PER_NS);

  return {pathLength, deltaTime};
}

std::pair<float, float> computeHelixPathAndTimeToPoint(const edm4hep::TrackState& ts,
                                                       const edm4hep::Vector3f& target,
                                                       float beta) {
  const float D0    = ts.D0;
  const float phi0  = ts.phi;
  const float omega = ts.omega;
  const float tanL  = ts.tanLambda;

  const float x1 = ts.referencePoint.x;
  const float y1 = ts.referencePoint.y;
  const float x2 = target.x;
  const float y2 = target.y;

  if (std::fabs(omega) < 1e-9f) {
    float dx = x2 - x1;
    float dy = y2 - y1;
    float dz = target.z - ts.referencePoint.z;
    float pathLength = std::sqrt(dx * dx + dy * dy + dz * dz);
    return {pathLength, pathLength / (beta * C_MM_PER_NS)};
  }

  const float R  = 1.0f / std::fabs(omega);
  const float xc = x1 + (D0 + R) * std::sin(phi0);
  const float yc = y1 - (D0 + R) * std::cos(phi0);

  const float phi1 = std::atan2(y1 - yc, x1 - xc);
  const float phi2 = std::atan2(y2 - yc, x2 - xc);

  float dphi = phi2 - phi1;
  if (dphi >  M_PI) dphi -= 2.0f * M_PI;
  if (dphi < -M_PI) dphi += 2.0f * M_PI;

  const float pathLength = std::fabs(dphi / omega) * std::sqrt(1.f + tanL * tanL);
  return {pathLength, pathLength / (beta * C_MM_PER_NS)};
}

std::pair<float, float> computeMomentum(const edm4hep::TrackState& ts, float Bz) {
  constexpr float a = 3e-4f; // GeV mm^-1 T^-1

  const float omega = ts.omega;
  const float tanL  = ts.tanLambda;

  if (std::fabs(omega) < 1e-9f)
    return {0.f, 0.f};

  const float pT = a * std::fabs(Bz / omega);
  const float p  = pT * std::sqrt(1.0f + tanL * tanL);

  return {pT, p};
}

} // namespace TrackUtils

std::pair<float, float> compute_mean_and_std(std::vector<float> v) {
  const float sum  = std::accumulate(v.begin(), v.end(), 0.f);
  const float mean = sum / static_cast<float>(v.size());

  std::vector<float> diff(v.size());
  std::transform(v.begin(), v.end(), diff.begin(), [&mean](float x) { return x - mean; });
  const float sq_sum = std::inner_product(diff.begin(), diff.end(), diff.begin(), 0.f);
  const float stdev  = std::sqrt(sq_sum / static_cast<float>(v.size()));

  return {mean, stdev};
}

std::pair<float, float> compute_weighted_mean_and_std(const std::vector<float>& v,
                                                      const std::vector<float>& sigma) {
  std::vector<float> w(v.size());
  std::transform(sigma.begin(), sigma.end(), w.begin(), [](float s) { return 1.f / (s * s); });

  const float wsum   = std::accumulate(w.begin(), w.end(), 0.f);
  const float wmean  = std::inner_product(v.begin(), v.end(), w.begin(), 0.f) / wsum;
  const float werror = std::sqrt(1.f / wsum);

  return {wmean, werror};
}
