// Copyright (c) 2017 Computer Vision Center (CVC) at the Universitat Autonoma
// de Barcelona (UAB).
//
// This work is licensed under the terms of the MIT license.
// For a copy, see <https://opensource.org/licenses/MIT>.

#include <carla/PythonUtil.h>
#include <carla/client/ClientSideSensor.h>
#include <carla/client/LaneInvasionSensor.h>
#include <carla/client/Sensor.h>
#include <carla/client/ServerSideSensor.h>
#include <carla/rpc/CameraPostprocessSettings.h>

static void SubscribeToStream(carla::client::Sensor &self, boost::python::object callback) {
  self.Listen(MakeCallback(std::move(callback)));
}

static void SetIgnoredVehiclesList(carla::client::ServerSideSensor &self, boost::python::list vehicle_ids) {
  self.SetIgnoredVehicles(PythonLitstToVector<carla::rpc::ActorId>(vehicle_ids));
}

static void SubscribeToGBuffer(
  carla::client::ServerSideSensor &self,
  uint32_t GBufferId,
  boost::python::object callback) {
  self.ListenToGBuffer(GBufferId, MakeCallback(std::move(callback)));
}

void export_sensor() {
  using namespace boost::python;
  namespace cc = carla::client;
  namespace cr = carla::rpc;

  class_<cr::CameraPostprocessSettings>("CameraPostprocessSettings")
    .def_readwrite("enable_postprocess_effects", &cr::CameraPostprocessSettings::enable_postprocess_effects)
    .def_readwrite("enable_vignette", &cr::CameraPostprocessSettings::enable_vignette)
    .def_readwrite("target_gamma", &cr::CameraPostprocessSettings::target_gamma)
    .def_readwrite("exposure_mode", &cr::CameraPostprocessSettings::exposure_mode)
    .def_readwrite("exposure_compensation", &cr::CameraPostprocessSettings::exposure_compensation)
    .def_readwrite("shutter_speed", &cr::CameraPostprocessSettings::shutter_speed)
    .def_readwrite("iso", &cr::CameraPostprocessSettings::iso)
    .def_readwrite("fstop", &cr::CameraPostprocessSettings::fstop)
    .def_readwrite("min_fstop", &cr::CameraPostprocessSettings::min_fstop)
    .def_readwrite("blade_count", &cr::CameraPostprocessSettings::blade_count)
    .def_readwrite("exposure_min_bright", &cr::CameraPostprocessSettings::exposure_min_bright)
    .def_readwrite("exposure_max_bright", &cr::CameraPostprocessSettings::exposure_max_bright)
    .def_readwrite("exposure_speed_up", &cr::CameraPostprocessSettings::exposure_speed_up)
    .def_readwrite("exposure_speed_down", &cr::CameraPostprocessSettings::exposure_speed_down)
    .def_readwrite("calibration_constant", &cr::CameraPostprocessSettings::calibration_constant)
    .def_readwrite("histogram_log_min", &cr::CameraPostprocessSettings::histogram_log_min)
    .def_readwrite("histogram_log_max", &cr::CameraPostprocessSettings::histogram_log_max)
    .def_readwrite("focal_distance", &cr::CameraPostprocessSettings::focal_distance)
    .def_readwrite("blur_amount", &cr::CameraPostprocessSettings::blur_amount)
    .def_readwrite("blur_radius", &cr::CameraPostprocessSettings::blur_radius)
    .def_readwrite("motion_blur_intensity", &cr::CameraPostprocessSettings::motion_blur_intensity)
    .def_readwrite("motion_blur_max_distortion", &cr::CameraPostprocessSettings::motion_blur_max_distortion)
    .def_readwrite("motion_blur_min_object_screen_size", &cr::CameraPostprocessSettings::motion_blur_min_object_screen_size)
    .def_readwrite("slope", &cr::CameraPostprocessSettings::slope)
    .def_readwrite("toe", &cr::CameraPostprocessSettings::toe)
    .def_readwrite("shoulder", &cr::CameraPostprocessSettings::shoulder)
    .def_readwrite("black_clip", &cr::CameraPostprocessSettings::black_clip)
    .def_readwrite("white_clip", &cr::CameraPostprocessSettings::white_clip)
    .def_readwrite("temp", &cr::CameraPostprocessSettings::temp)
    .def_readwrite("tint", &cr::CameraPostprocessSettings::tint)
    .def_readwrite("chromatic_aberration_intensity", &cr::CameraPostprocessSettings::chromatic_aberration_intensity)
    .def_readwrite("chromatic_aberration_offset", &cr::CameraPostprocessSettings::chromatic_aberration_offset)
    .def_readwrite("bloom_method", &cr::CameraPostprocessSettings::bloom_method)
    .def_readwrite("bloom_intensity", &cr::CameraPostprocessSettings::bloom_intensity)
    .def_readwrite("bloom_threshold", &cr::CameraPostprocessSettings::bloom_threshold)
    .def_readwrite("lens_flare_intensity", &cr::CameraPostprocessSettings::lens_flare_intensity)
  ;

  class_<cc::Sensor, bases<cc::Actor>, boost::noncopyable, boost::shared_ptr<cc::Sensor>>("Sensor", no_init)
    .def("listen", &SubscribeToStream, (arg("callback")))
    .def("is_listening", &cc::Sensor::IsListening)
    .def("stop", &cc::Sensor::Stop)
    .def(self_ns::str(self_ns::self))
  ;

  class_<cc::ServerSideSensor, bases<cc::Sensor>, boost::noncopyable, boost::shared_ptr<cc::ServerSideSensor>>
      ("ServerSideSensor", no_init)
    .def("enable_gbuffers", &cc::ServerSideSensor::EnableGBuffers, (arg("enable")))
    .def("set_ignored_vehicles", &SetIgnoredVehiclesList, (arg("vehicle_ids")))
    .def("get_ignored_vehicles", &cc::ServerSideSensor::GetIgnoredVehicles)
    .def("listen_to_gbuffer", &SubscribeToGBuffer, (arg("gbuffer_id"), arg("callback")))
    .def("is_listening_gbuffer", &cc::ServerSideSensor::IsListeningGBuffer, (arg("gbuffer_id")))
    .def("stop_gbuffer", &cc::ServerSideSensor::StopGBuffer, (arg("gbuffer_id")))
    .def("get_camera_postprocess_settings", &cc::ServerSideSensor::GetCameraPostprocessSettings)
    .def("set_camera_postprocess_settings", &cc::ServerSideSensor::SetCameraPostprocessSettings, (arg("settings")))
    .def("copy_camera_postprocess_settings_to", &cc::ServerSideSensor::CopyCameraPostprocessSettingsTo, (arg("target_sensor")))
    .def("enable_for_ros", &cc::ServerSideSensor::EnableForROS)
    .def("disable_for_ros", &cc::ServerSideSensor::DisableForROS)
    .def("is_enabled_for_ros", &cc::ServerSideSensor::IsEnabledForROS)
    .def("send", &cc::ServerSideSensor::Send, (arg("message")))
    .def(self_ns::str(self_ns::self))
  ;

  class_<cc::ClientSideSensor, bases<cc::Sensor>, boost::noncopyable, boost::shared_ptr<cc::ClientSideSensor>>
      ("ClientSideSensor", no_init)
    .def(self_ns::str(self_ns::self))
  ;

  class_<cc::LaneInvasionSensor, bases<cc::ClientSideSensor>, boost::noncopyable, boost::shared_ptr<cc::LaneInvasionSensor>>
      ("LaneInvasionSensor", no_init)
    .def(self_ns::str(self_ns::self))
  ;

}
