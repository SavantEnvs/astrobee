// Fuzz the keepout-zone JSON loader: jsonloader::ReadKeepoutFile reads a zone
// file from disk and builds the Keepout boxes.
#include <jsonloader/keepout.h>
#include <jsonloader/keepoutio.h>
#include "fuzz_common.h"

extern "C" int LLVMFuzzerInitialize(int*, char***) { fuzz::Init(); return 0; }

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  std::string path = fuzz::WriteTemp(data, size, ".json");
  try {
    jsonloader::Keepout zone(true);
    if (jsonloader::ReadKeepoutFile(path, &zone)) {
      jsonloader::Keepout other(false);
      other.Merge(zone);
    }
  } catch (const std::exception&) {
  }
  unlink(path.c_str());
  return 0;
}
