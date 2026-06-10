// Copyright (c) 2026 Computer Vision Center (CVC) at the Universitat Autonoma
// de Barcelona (UAB).
//
// This work is licensed under the terms of the MIT license.
// For a copy, see <https://opensource.org/licenses/MIT>.

#pragma once

#include "carla/MsgPack.h"

#include <cstdint>
#include <string>

namespace carla {
namespace rpc {

  class CameraPostprocessSettings {
  public:

    CameraPostprocessSettings() = default;

    bool enable_postprocess_effects = true;
    bool enable_vignette = true;
    float target_gamma = 2.2f;

    std::string exposure_mode = "histogram";
    float exposure_compensation = 0.0f;
    float shutter_speed = 200.0f;
    float iso = 100.0f;
    float fstop = 1.4f;
    float min_fstop = 1.2f;
    int32_t blade_count = 5;
    float exposure_min_bright = 10.0f;
    float exposure_max_bright = 12.0f;
    float exposure_speed_up = 3.0f;
    float exposure_speed_down = 1.0f;
    float calibration_constant = 16.0f;
    float histogram_log_min = 1.0f;
    float histogram_log_max = 12.0f;

    float focal_distance = 1000.0f;
    float blur_amount = 1.0f;
    float blur_radius = 0.0f;
    float motion_blur_intensity = 0.45f;
    float motion_blur_max_distortion = 0.35f;
    float motion_blur_min_object_screen_size = 0.1f;

    float slope = 0.88f;
    float toe = 0.55f;
    float shoulder = 0.26f;
    float black_clip = 0.0f;
    float white_clip = 0.04f;

    float temp = 6500.0f;
    float tint = 0.0f;
    float chromatic_aberration_intensity = 0.0f;
    float chromatic_aberration_offset = 0.0f;
    int32_t bloom_method = 1;
    float bloom_intensity = 0.675f;
    float bloom_threshold = -1.0f;
    float lens_flare_intensity = 0.1f;

    MSGPACK_DEFINE_ARRAY(
        enable_postprocess_effects,
        enable_vignette,
        target_gamma,
        exposure_mode,
        exposure_compensation,
        shutter_speed,
        iso,
        fstop,
        min_fstop,
        blade_count,
        exposure_min_bright,
        exposure_max_bright,
        exposure_speed_up,
        exposure_speed_down,
        calibration_constant,
        histogram_log_min,
        histogram_log_max,
        focal_distance,
        blur_amount,
        blur_radius,
        motion_blur_intensity,
        motion_blur_max_distortion,
        motion_blur_min_object_screen_size,
        slope,
        toe,
        shoulder,
        black_clip,
        white_clip,
        temp,
        tint,
        chromatic_aberration_intensity,
        chromatic_aberration_offset,
        bloom_method,
        bloom_intensity,
        bloom_threshold,
        lens_flare_intensity);
  };

} // namespace rpc
} // namespace carla
