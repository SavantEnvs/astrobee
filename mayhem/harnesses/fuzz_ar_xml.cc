// Fuzz the AR-tag location XML loader used by marker tracking
// (marker_tracking::LoadARTagLocation, tinyxml-based).
#include <marker_tracking/arxmlio.h>
#include <tinyxml.h>
#include "fuzz_common.h"

extern "C" int LLVMFuzzerInitialize(int*, char***) { fuzz::Init(); return 0; }

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  std::string path = fuzz::WriteTemp(data, size, ".xml");
  // LoadARTagLocation's own preconditions (arxmlio.cc, LoadARTagLocation): the file
  // must load as XML and its first element must be <tags>; otherwise it LOG(FATAL)s
  // before parsing any tag. Reject those inputs so the fuzzer explores the tag parser.
  {
    TiXmlDocument doc(path);
    TiXmlElement* root = doc.LoadFile() ? TiXmlHandle(&doc).FirstChildElement().Element() : nullptr;
    if (!root || root->ValueStr() != "tags") {
      unlink(path.c_str());
      return -1;
    }
  }
  try {
    marker_tracking::ARTagMap tags;
    marker_tracking::LoadARTagLocation(path, &tags);
  } catch (const std::exception&) {
  }
  unlink(path.c_str());
  return 0;
}
