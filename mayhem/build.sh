#!/usr/bin/env bash
# mayhem/build.sh — build astrobee's ROS-free parser libraries straight from source
# (no catkin/ROS needed for these packages) plus libFuzzer harnesses, standalone
# reproducers, and the jsonloader gtest suite (normal flags) for mayhem/test.sh.
set -euo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
: "${SANITIZER_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer}"
: "${DEBUG_FLAGS:=-g -gdwarf-3}"
: "${CC:=clang}" ; : "${CXX:=clang++}" ; : "${LIB_FUZZING_ENGINE:=-fsanitize=fuzzer}"
: "${MAYHEM_JOBS:=$(nproc)}"
: "${COVERAGE_FLAGS=}"
export SANITIZER_FLAGS DEBUG_FLAGS CC CXX LIB_FUZZING_ENGINE MAYHEM_JOBS COVERAGE_FLAGS

cd "$SRC"
OUT="$SRC/mayhem/out"
mkdir -p "$OUT/obj-fuzz" "$OUT/obj-test"

INCS=(-I"$SRC/shared/jsonloader/include" -I"$SRC/shared/config_reader/include"
      -I"$SRC/shared/ff_common/include" -I"$SRC/localization/camera/include"
      -I"$SRC/localization/marker_tracking/include"
      -I/usr/include/eigen3 -I/usr/include/jsoncpp -I/usr/include/luajit-2.1
      -I/usr/include/opencv4)

LIB_SRCS=(
  shared/jsonloader/src/command.cc shared/jsonloader/src/command_repo.cc
  shared/jsonloader/src/keepout.cc shared/jsonloader/src/keepoutio.cc
  shared/jsonloader/src/plan.cc shared/jsonloader/src/planio.cc
  shared/jsonloader/src/validation.cc
  localization/camera/src/camera_params.cc
  localization/marker_tracking/src/marker_tracking/arxmlio.cc
)
SYS_LIBS=(-ljsoncpp -lglog -lgflags -lboost_filesystem -ltinyxml
          -lopencv_calib3d -lopencv_imgproc -lopencv_core -lpthread -ldl -lm)

# compile <objdir> <flags...> : compile every library source into objdir
compile_lib() {
  local dir="$1"; shift
  local objs=()
  for s in "${LIB_SRCS[@]}"; do
    local o="$dir/$(echo "$s" | tr '/' '_').o"
    objs+=("$o")
    echo "$CXX -std=c++14 $* -c $s -o $o"
  done | xargs -P "$MAYHEM_JOBS" -I{} sh -c '{}'
}

# 1) Project sources with sanitizers + DWARF 3.
# camera_params.cc also defines a ConfigReader-based constructor that no harness uses. Its
# dependency, shared/config_reader/src/config_reader.cc, does not compile with clang-19 or
# g++-14 (ReadUInt: `if (val < 0)` compares a pointer with 0, ill-formed since C++11), so
# instead of building it we put each function in its own section and let the linker
# drop the unused constructor (-ffunction-sections + lld --gc-sections; ld.bfd keeps it
# alive through the sanitizer-coverage pc-table).
FUZZ_FLAGS="$SANITIZER_FLAGS $DEBUG_FLAGS -O1 -fsanitize=fuzzer-no-link -ffunction-sections -fdata-sections"
compile_lib "$OUT/obj-fuzz" $FUZZ_FLAGS "${INCS[@]}"
FUZZ_OBJS=("$OUT"/obj-fuzz/*.o)

$CXX $SANITIZER_FLAGS $DEBUG_FLAGS -c "$SRC/mayhem/lsan_off.cc" -o "$OUT/lsan_off.o"
$CC $SANITIZER_FLAGS $DEBUG_FLAGS -c "$STANDALONE_FUZZ_MAIN" -o "$OUT/standalone_main.o"

# 2) Harnesses: libFuzzer binary + standalone reproducer.
for h in fuzz_plan fuzz_keepout fuzz_ar_xml fuzz_camera_params; do
  $CXX -std=c++14 $FUZZ_FLAGS "${INCS[@]}" -c "$SRC/mayhem/harnesses/$h.cc" -o "$OUT/$h.o"
  $CXX $SANITIZER_FLAGS $DEBUG_FLAGS $LIB_FUZZING_ENGINE "$OUT/$h.o" "${FUZZ_OBJS[@]}" \
      "$OUT/lsan_off.o" -fuse-ld=lld -Wl,--gc-sections "${SYS_LIBS[@]}" -o "$OUT/$h"
  $CXX $SANITIZER_FLAGS $DEBUG_FLAGS "$OUT/$h.o" "${FUZZ_OBJS[@]}" "$OUT/standalone_main.o" \
      "$OUT/lsan_off.o" -fuse-ld=lld -Wl,--gc-sections "${SYS_LIBS[@]}" -o "$OUT/$h-standalone"
done

# 2b) Vive USB interrupt-report decoders (plain C; vive.c/vive_usb.c need a live libusb
#     device and are not linked). The decoders read report fields through casts such as
#     *((int16_t*)(buf+1)); every report trips UBSan's alignment check on that (benign on
#     x86), so only -fsanitize=alignment is relaxed, and only for these objects.
VIVE_FLAGS="$SANITIZER_FLAGS -fno-sanitize=alignment"
VIVE=hardware/vive/src/vive_driver
VIVE_OBJS=()
for c in vive_data_button vive_data_imu vive_data_light vive_data_ootx vive_dev_tracker vive_dev_watchman; do
  $CC $VIVE_FLAGS $DEBUG_FLAGS -O1 -fsanitize=fuzzer-no-link -I"$SRC/hardware/vive/include" -I"$SRC/$VIVE" \
      -c "$SRC/$VIVE/$c.c" -o "$OUT/vive_$c.o"
  VIVE_OBJS+=("$OUT/vive_$c.o")
done
$CC $SANITIZER_FLAGS $DEBUG_FLAGS -O1 -fsanitize=fuzzer-no-link -I"$SRC/hardware/vive/include" -I"$SRC/$VIVE" \
    -c "$SRC/mayhem/harnesses/fuzz_vive_reports.c" -o "$OUT/fuzz_vive_reports.o"
$CXX $SANITIZER_FLAGS $DEBUG_FLAGS $LIB_FUZZING_ENGINE "$OUT/fuzz_vive_reports.o" "${VIVE_OBJS[@]}" \
    "$OUT/lsan_off.o" -lz -lm -o "$OUT/fuzz_vive_reports"
$CXX $SANITIZER_FLAGS $DEBUG_FLAGS "$OUT/fuzz_vive_reports.o" "${VIVE_OBJS[@]}" "$OUT/standalone_main.o" \
    "$OUT/lsan_off.o" -lz -lm -o "$OUT/fuzz_vive_reports-standalone"

# 3) Upstream's jsonloader gtest suite, normal flags (no sanitizers).
LIB_SRCS=(shared/jsonloader/src/command.cc shared/jsonloader/src/command_repo.cc
  shared/jsonloader/src/keepout.cc shared/jsonloader/src/keepoutio.cc
  shared/jsonloader/src/plan.cc shared/jsonloader/src/planio.cc
  shared/jsonloader/src/validation.cc)
compile_lib "$OUT/obj-test" -O1 $COVERAGE_FLAGS "${INCS[@]}"
for t in test_command test_keepout test_keepoutio test_plan test_validation; do
  $CXX -std=c++14 -O1 $COVERAGE_FLAGS "${INCS[@]}" "$SRC/shared/jsonloader/test/$t.cxx" \
      "$OUT"/obj-test/*.o -lgtest -ljsoncpp -lglog -lgflags -lboost_filesystem -lpthread \
      -o "$OUT/$t"
done
echo "build.sh: done"
