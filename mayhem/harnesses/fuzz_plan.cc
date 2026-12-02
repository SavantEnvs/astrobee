// Fuzz the JSON plan (.fplan) loader: jsonloader::LoadPlan parses a plan
// uploaded by ground operators into stations, segments and commands.
#include <jsonloader/plan.h>
#include <jsonloader/planio.h>
#include <json/json.h>
#include "fuzz_common.h"

extern "C" int LLVMFuzzerInitialize(int*, char***) { fuzz::Init(); return 0; }

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  std::string s(reinterpret_cast<const char*>(data), size);
  try {
    jsonloader::Plan p = jsonloader::LoadPlan(s);
    if (p.valid()) {
      for (std::size_t i = 0; i < p.NumMilestones(); i++) (void)p.GetMilestone(i).IsSegment();
      for (auto const& seg : p.segments()) (void)seg.waypoints().size();
      (void)p.stations().size();
      (void)p.operating_limits().valid();
    }
  } catch (const std::exception&) {
    // Json::Exception: jsoncpp reports type mismatches by throwing.
  }
  return 0;
}
