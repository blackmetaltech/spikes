#!/usr/bin/env bash
# Cross-compile the spike GDExtension for Android arm64-v8a with the NDK: GSL, NEST (static libs) and libspike_gd.so.
#   ANDROID_NDK_ROOT=/path/to/ndk scripts/build-android.sh [debug|release]
# Output: godot/bin/android/arm64-v8a/libspike_gd_<mode>.so (the path godot/spike.gdextension names).
#
# STATUS: WRITTEN, NEVER RUN. The machine this was written on has no NDK and no Android device, and NEST has never been cross-compiled for this
# project. Expect to fix the first run: the places most likely to need it are marked "UNVERIFIED" below. Nothing else in the repo depends on this script.
# Needs: Android NDK r27 or newer (clang, libc++ shared or static; the ABI is arm64-v8a, API 24), cmake, ninja or make, a host python3 and curl,
# and the same pinned NEST commit and godot-cpp tag the desktop builds use (read from scripts/build-nest.sh and scripts/build-gd.sh).
# spike-run is NOT built or shipped: CHECK runs inside the game on a phone (godot/game/inproc_check.gd, docs/MOBILE.md).
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd); cd "$root"
mode=${1:-release}
case $mode in debug) cfg=Debug; gdtarget=template_debug ;; release) cfg=Release; gdtarget=template_release ;; *) echo "usage: $0 [debug|release]" >&2; exit 2 ;; esac
: "${ANDROID_NDK_ROOT:?set ANDROID_NDK_ROOT to the NDK directory (r27 or newer)}"
TOOLCHAIN="$ANDROID_NDK_ROOT/build/cmake/android.toolchain.cmake"
[ -f "$TOOLCHAIN" ] || { echo "no $TOOLCHAIN: ANDROID_NDK_ROOT is not an NDK" >&2; exit 1; }
ABI=arm64-v8a; API=${ANDROID_API:-24}
GSL_VERSION=${GSL_VERSION:-2.8}
NEST_REF=$(sed -n 's/^NEST_REF="\${NEST_REF:-\([0-9a-f]*\)}"$/\1/p' scripts/build-nest.sh)
GODOT_CPP_TAG=${GODOT_CPP_TAG:-godot-4.5-stable}
[ -n "$NEST_REF" ] || { echo "could not read NEST_REF from scripts/build-nest.sh" >&2; exit 1; }
out=build/android-$ABI; mkdir -p "$out"; out=$(cd "$out" && pwd)
cmk=(cmake -DCMAKE_TOOLCHAIN_FILE="$TOOLCHAIN" -DANDROID_ABI=$ABI -DANDROID_PLATFORM=android-$API -DANDROID_STL=c++_static -DCMAKE_POSITION_INDEPENDENT_CODE=ON -DCMAKE_BUILD_TYPE=$cfg)

# 1. GSL (autotools, static, PIC). UNVERIFIED: configure's cross checks; --host aarch64-linux-android with the NDK's clang wrapper is the usual recipe.
gsl_prefix=$out/gsl-install
if [ ! -f "$gsl_prefix/lib/libgsl.a" ]; then
  mkdir -p "$out/gsl-src"; cd "$out/gsl-src"
  [ -f "gsl-$GSL_VERSION.tar.gz" ] || curl -fsSLO "https://ftp.gnu.org/gnu/gsl/gsl-$GSL_VERSION.tar.gz"
  tar xzf "gsl-$GSL_VERSION.tar.gz"; cd "gsl-$GSL_VERSION"
  bin=$(ls -d "$ANDROID_NDK_ROOT"/toolchains/llvm/prebuilt/*/bin)
  export CC="$bin/aarch64-linux-android$API-clang" CXX="$bin/aarch64-linux-android$API-clang++" AR="$bin/llvm-ar" RANLIB="$bin/llvm-ranlib"
  ./configure --host=aarch64-linux-android --prefix="$gsl_prefix" --enable-static --disable-shared --with-pic >"$out/gsl.log" 2>&1
  make -j"$(nproc)" >>"$out/gsl.log" 2>&1 && make install >>"$out/gsl.log" 2>&1
  unset CC CXX AR RANLIB; cd "$root"
fi

# 2. NEST static libraries for arm64 (no MPI, no OpenMP, no Boost, no ltdl, GSL on). UNVERIFIED: NEST's CMake runs try_run checks (the NEST_EXITCODE_* values,
# see scripts/patches/0001-nest-mingw.patch and build-windows.sh, which has the same problem on Windows) that cannot run when cross-compiling: pass the Linux values
# for them if configure stops there. The generated headers and the `models` sources are architecture independent. NESTML sources come from scripts/build-nestml.sh as on the desktop.
nest_src=third_party/nest-simulator; nest_bld=$out/nest-build
[ -d "$nest_src/.git" ] || git clone -q https://github.com/nest/nest-simulator.git "$nest_src"
git -C "$nest_src" fetch -q --depth 1 origin "$NEST_REF" 2>/dev/null || true; git -C "$nest_src" checkout -q "$NEST_REF"
if [ ! -f "$nest_bld/nestkernel/libnestkernel.a" ]; then
  mkdir -p "$nest_bld"
  "${cmk[@]}" -S "$nest_src" -B "$nest_bld" -DCMAKE_INSTALL_PREFIX="$out/nest-install" -Dwith-mpi=OFF -Dwith-openmp=OFF -Dwith-boost=OFF -Dwith-ltdl=OFF \
    -Dwith-gsl="$gsl_prefix" -DCMAKE_FIND_ROOT_PATH="$gsl_prefix" -Dwith-python=OFF >"$out/nest-configure.log" 2>&1 || { tail -30 "$out/nest-configure.log"; exit 1; }
  cmake --build "$nest_bld" -j"$(nproc)" --target models nestkernel nestutil
fi

# 3. godot-cpp for Android, then the extension. engine/CMakeLists.txt takes -DNEST_BLD and the GSL archives from CMAKE_FIND_ROOT_PATH / CMAKE_LIBRARY_PATH.
./scripts/build-gd.sh fetch
"${cmk[@]}" -S . -B "$out/gd-$mode" -DSPIKE_BUILD_TESTS=OFF -DSPIKE_BUILD_GDEXT=ON -DGODOTCPP_TARGET=$gdtarget -DNEST_BLD="$nest_bld" \
  -DCMAKE_FIND_ROOT_PATH="$gsl_prefix" -DCMAKE_LIBRARY_PATH="$gsl_prefix/lib" >"$out/gd-configure.log" 2>&1 || { tail -30 "$out/gd-configure.log"; exit 1; }
cmake --build "$out/gd-$mode" -j"$(nproc)" --target spike_gd
mkdir -p godot/bin/android/$ABI
cp -f "$out/gd-$mode/gd-out/libspike_gd.so" "godot/bin/android/$ABI/libspike_gd_$mode.so"
echo "built godot/bin/android/$ABI/libspike_gd_$mode.so (never run on a device; see docs/MOBILE.md)"
