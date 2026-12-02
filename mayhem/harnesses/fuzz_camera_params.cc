// Fuzz the camera calibration loader: camera::CameraParameters(file) parses an
// OpenCV FileStorage calibration (XML/YAML/JSON) and sets up the distortion
// model; then convert a few points through it.
#include <camera/camera_params.h>
#include <opencv2/core/core.hpp>
#include "fuzz_common.h"

extern "C" int LLVMFuzzerInitialize(int*, char***) { fuzz::Init(); return 0; }

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  // OpenCV picks the parser from the extension; the first byte selects it so
  // every FileStorage format is reachable.
  if (size < 1) return -1;
  static const char* kExt[] = {".xml", ".yml", ".json"};
  const char* ext = kExt[data[0] % 3];
  std::string path = fuzz::WriteTemp(data + 1, size - 1, ext);
  try {
    camera::CameraParameters params(path);
    Eigen::Vector2d in(10.0, 20.0), out;
    params.Convert<camera::DISTORTED, camera::UNDISTORTED>(in, &out);
    params.Convert<camera::UNDISTORTED, camera::DISTORTED>(in, &out);
    params.Convert<camera::DISTORTED_C, camera::UNDISTORTED_C>(in, &out);
    params.Convert<camera::UNDISTORTED_C, camera::DISTORTED_C>(in, &out);
  } catch (const std::exception&) {
    // cv::Exception: OpenCV FileStorage reports parse errors by throwing.
  }
  unlink(path.c_str());
  return 0;
}
