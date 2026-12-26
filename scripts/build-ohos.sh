#!/usr/bin/env bash
# Build SwiftShader (libvk_swiftshader.so) for OpenHarmony / Oniro.
# Works on macOS (local development) and Linux (CI) right after a fresh checkout.

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"

ARCH="${OHOS_ARCH:-arm64-v8a}"
BUILD_TYPE="${BUILD_TYPE:-Release}"
BUILD_DIR=""
OUTPUT_PATH=""
OHOS_NDK_ARG="${OHOS_NDK:-}"
DO_STRIP=1
DO_CLEAN=0
JOBS=""

usage() {
  cat <<'EOF'
Usage: scripts/build-ohos.sh [options]

Build libvk_swiftshader.so for OpenHarmony / Oniro using the OHOS NDK.

Options:
  --arch <abi>          Target ABI: arm64-v8a (default), x86_64, armeabi-v7a
  --build-type <type>   CMake build type: Release (default), RelWithDebInfo, Debug
  --build-dir <dir>     Custom CMake build directory
  --output <path>       Copy the resulting .so (stripped by default) to <path>
  --ndk <path>          Path to OHOS NDK native root (overrides OHOS_NDK)
  --no-strip            Do not produce a stripped .so (and copy unstripped to --output)
  --clean               Remove the build directory before configuring
  -j, --jobs <N>        Parallel build jobs (default: auto-detected CPU count)
  -h, --help            Show this help message

Environment variables:
  OHOS_NDK              Path to OpenHarmony native SDK directory
  OHOS_SDK_NATIVE       Alternative env var for native SDK directory
  OHOS_SDK_HOME         Parent SDK dir containing native/
  DEVECO_SDK_HOME       DevEco SDK dir containing default/openharmony/native/
  OHOS_ARCH             Default target ABI
  BUILD_TYPE            Default CMake build type
EOF
}

while [[ $# -gt 0 ]]; do
  case "$1" in
    --arch)
      ARCH="${2:?--arch requires a value}"
      shift 2
      ;;
    --build-type)
      BUILD_TYPE="${2:?--build-type requires a value}"
      shift 2
      ;;
    --build-dir)
      BUILD_DIR="${2:?--build-dir requires a value}"
      shift 2
      ;;
    --output)
      OUTPUT_PATH="${2:?--output requires a value}"
      shift 2
      ;;
    --ndk)
      OHOS_NDK_ARG="${2:?--ndk requires a value}"
      shift 2
      ;;
    --no-strip)
      DO_STRIP=0
      shift
      ;;
    --clean)
      DO_CLEAN=1
      shift
      ;;
    -j|--jobs)
      JOBS="${2:?--jobs requires a value}"
      shift 2
      ;;
    -h|--help)
      usage
      exit 0
      ;;
    *)
      echo "Error: unknown option '$1'" >&2
      usage >&2
      exit 1
      ;;
  esac
done

detect_ohos_ndk() {
  local candidates=()
  if [[ -n "${OHOS_NDK_ARG}" ]]; then
    candidates+=("${OHOS_NDK_ARG}")
  fi
  if [[ -n "${OHOS_SDK_NATIVE:-}" ]]; then
    candidates+=("${OHOS_SDK_NATIVE}")
  fi
  if [[ -n "${OHOS_SDK_HOME:-}" ]]; then
    candidates+=("${OHOS_SDK_HOME}/native" "${OHOS_SDK_HOME}/default/openharmony/native")
  fi
  if [[ -n "${DEVECO_SDK_HOME:-}" ]]; then
    candidates+=("${DEVECO_SDK_HOME}/default/openharmony/native" "${DEVECO_SDK_HOME}/native")
  fi
  # Common macOS DevEco Studio and Linux CI / command-line-tools locations
  candidates+=(
    "/Applications/DevEco-Studio.app/Contents/sdk/default/openharmony/native"
    "/opt/ohos-sdk/native"
    "/opt/command-line-tools/sdk/default/openharmony/native"
    "${HOME}/command-line-tools/sdk/default/openharmony/native"
    "${HOME}/ohos-sdk/native"
  )

  local dir
  for dir in "${candidates[@]}"; do
    if [[ -n "${dir}" && -f "${dir}/build/cmake/ohos.toolchain.cmake" ]]; then
      echo "${dir}"
      return 0
    fi
  done
  return 1
}

detect_jobs() {
  if [[ -n "${JOBS}" ]]; then
    echo "${JOBS}"
    return
  fi
  if command -v nproc >/dev/null 2>&1; then
    nproc
  elif command -v sysctl >/dev/null 2>&1; then
    sysctl -n hw.ncpu
  else
    echo 4
  fi
}

arch_short_name() {
  case "$1" in
    arm64-v8a)   echo "arm64" ;;
    x86_64)      echo "x86_64" ;;
    armeabi-v7a) echo "arm" ;;
    *)
      echo "Error: unsupported --arch '$1' (expected arm64-v8a, x86_64, or armeabi-v7a)" >&2
      exit 1
      ;;
  esac
}

ARCH_SHORT="$(arch_short_name "${ARCH}")"

if ! OHOS_NDK_DIR="$(detect_ohos_ndk)"; then
  echo "Error: could not locate OHOS NDK (ohos.toolchain.cmake not found)." >&2
  echo "Set OHOS_NDK=/path/to/openharmony/native or pass --ndk <path>." >&2
  exit 1
fi

TOOLCHAIN_FILE="${OHOS_NDK_DIR}/build/cmake/ohos.toolchain.cmake"

if [[ -x "${OHOS_NDK_DIR}/build-tools/cmake/bin/cmake" ]]; then
  CMAKE_BIN="${OHOS_NDK_DIR}/build-tools/cmake/bin/cmake"
elif command -v cmake >/dev/null 2>&1; then
  CMAKE_BIN="$(command -v cmake)"
else
  echo "Error: cmake not found in OHOS NDK or PATH." >&2
  exit 1
fi

if [[ -x "${OHOS_NDK_DIR}/build-tools/cmake/bin/ninja" ]]; then
  NINJA_BIN="${OHOS_NDK_DIR}/build-tools/cmake/bin/ninja"
elif command -v ninja >/dev/null 2>&1; then
  NINJA_BIN="$(command -v ninja)"
else
  echo "Error: ninja not found in OHOS NDK or PATH." >&2
  exit 1
fi

LLVM_STRIP_BIN="${OHOS_NDK_DIR}/llvm/bin/llvm-strip"
LLVM_READELF_BIN="${OHOS_NDK_DIR}/llvm/bin/llvm-readelf"

if [[ -z "${BUILD_DIR}" ]]; then
  BUILD_DIR="${REPO_ROOT}/build-ohos-${ARCH_SHORT}"
fi

NUM_JOBS="$(detect_jobs)"

echo "==> SwiftShader OHOS Build"
echo "    Repo:       ${REPO_ROOT}"
echo "    OHOS NDK:   ${OHOS_NDK_DIR}"
echo "    Arch:       ${ARCH}"
echo "    Build type: ${BUILD_TYPE}"
echo "    Build dir:  ${BUILD_DIR}"
echo "    Jobs:       ${NUM_JOBS}"

if [[ "${DO_CLEAN}" -eq 1 && -d "${BUILD_DIR}" ]]; then
  echo "==> Cleaning ${BUILD_DIR}"
  rm -rf "${BUILD_DIR}"
fi

echo "==> Configuring CMake..."
"${CMAKE_BIN}" \
  -G Ninja \
  -S "${REPO_ROOT}" \
  -B "${BUILD_DIR}" \
  -DCMAKE_MAKE_PROGRAM="${NINJA_BIN}" \
  -DCMAKE_TOOLCHAIN_FILE="${TOOLCHAIN_FILE}" \
  -DOHOS_ARCH="${ARCH}" \
  -DOHOS_STL=c++_static \
  -DCMAKE_BUILD_TYPE="${BUILD_TYPE}" \
  -DSWIFTSHADER_BUILD_TESTS=OFF \
  -DSWIFTSHADER_BUILD_BENCHMARKS=OFF \
  -DSWIFTSHADER_BUILD_PVR=OFF

echo "==> Building vk_swiftshader..."
"${CMAKE_BIN}" --build "${BUILD_DIR}" --target vk_swiftshader -j "${NUM_JOBS}"

UNSTRIPPED_SO="${BUILD_DIR}/OHOS/libvk_swiftshader.so"
STRIPPED_SO="${BUILD_DIR}/OHOS/libvk_swiftshader.stripped.so"

if [[ ! -f "${UNSTRIPPED_SO}" ]]; then
  echo "Error: expected output not found at ${UNSTRIPPED_SO}" >&2
  exit 1
fi

FINAL_SO="${UNSTRIPPED_SO}"
if [[ "${DO_STRIP}" -eq 1 ]]; then
  if [[ ! -x "${LLVM_STRIP_BIN}" ]]; then
    echo "Error: llvm-strip not found at ${LLVM_STRIP_BIN} (use --no-strip to skip)" >&2
    exit 1
  fi
  echo "==> Stripping ${UNSTRIPPED_SO} -> ${STRIPPED_SO}"
  cp "${UNSTRIPPED_SO}" "${STRIPPED_SO}"
  "${LLVM_STRIP_BIN}" --strip-unneeded "${STRIPPED_SO}"
  FINAL_SO="${STRIPPED_SO}"
fi

if [[ -n "${OUTPUT_PATH}" ]]; then
  mkdir -p "$(dirname "${OUTPUT_PATH}")"
  cp "${FINAL_SO}" "${OUTPUT_PATH}"
  echo "==> Copied artifact to ${OUTPUT_PATH}"
fi

echo "==> Build complete:"
ls -lh "${UNSTRIPPED_SO}"
if [[ "${DO_STRIP}" -eq 1 ]]; then
  ls -lh "${STRIPPED_SO}"
fi

if [[ -x "${LLVM_READELF_BIN}" ]]; then
  echo "==> ELF dynamic dependencies:"
  "${LLVM_READELF_BIN}" -d "${FINAL_SO}" | grep -E "NEEDED|SONAME" || true
fi
