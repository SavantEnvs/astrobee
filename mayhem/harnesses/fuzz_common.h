// Shared helpers for the astrobee fuzz harnesses.
#pragma once
#include <glog/logging.h>
#include <stdint.h>
#include <stdlib.h>
#include <unistd.h>
#include <cstdio>
#include <string>

namespace fuzz {

// astrobee's loaders report some malformed input with LOG(FATAL), which aborts
// the process exactly as it would in flight software; those aborts are left as
// findings. Logging is quieted once at start-up (read-only afterwards).
inline void Init() {
  static bool done = false;
  if (done) return;
  done = true;
  google::InitGoogleLogging("fuzz");
  FLAGS_minloglevel = 2;      // ERROR and FATAL only
  FLAGS_logtostderr = true;
}

// Write the input to a fresh file in $TMPDIR (fallback /tmp); caller unlinks.
inline std::string WriteTemp(const uint8_t* data, size_t size, const char* suffix) {
  const char* dir = getenv("TMPDIR");
  if (!dir || !*dir) dir = "/tmp";
  std::string path = std::string(dir) + "/astrobee_fuzz_XXXXXX" + suffix;
  int fd = mkstemps(&path[0], (int)std::string(suffix).size());
  if (fd < 0) abort();
  size_t off = 0;
  while (off < size) {
    ssize_t n = write(fd, data + off, size - off);
    if (n <= 0) abort();
    off += (size_t)n;
  }
  close(fd);
  return path;
}

}  // namespace fuzz
