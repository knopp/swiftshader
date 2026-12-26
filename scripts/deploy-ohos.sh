#!/usr/bin/env bash
# Deploy libvk_swiftshader.so to a connected OpenHarmony / Oniro emulator or device via hdc.
# Works on macOS (local development) and Linux (CI).

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"

ARCH="${OHOS_ARCH:-arm64-v8a}"
LIB_PATH=""
REMOTE_PATH=""
HDC_ARG="${HDC:-}"
TARGET="${HDC_TARGET:-}"
USE_UNSTRIPPED=0
ENABLE_SW_SYNC=1
DO_RESTORE=0

usage() {
  cat <<'EOF'
Usage: scripts/deploy-ohos.sh [options]

Deploy libvk_swiftshader.so to an OpenHarmony / Oniro emulator or device.

Options:
  --lib <path>          Path to libvk_swiftshader.so (default: build-ohos-<arch>/OHOS/libvk_swiftshader.stripped.so)
  --arch <abi>          Target ABI: arm64-v8a (default), x86_64, armeabi-v7a
  -t, --target <key>    hdc target connect key (e.g. 127.0.0.1:15555; overrides HDC_TARGET)
  --remote-path <path>  On-device destination (default: /vendor/lib64/chipsetsdk/libvk_swiftshader.so)
  --unstripped          Prefer unstripped libvk_swiftshader.so from the default build dir
  --no-sw-sync          Do not chmod 666 /sys/kernel/debug/sync/sw_sync
  --restore             Restore <remote-path>.bak back to <remote-path>
  --hdc <path>          Path to hdc binary (overrides HDC)
  -h, --help            Show this help message

Environment variables:
  HDC                   Path to hdc binary
  HDC_TARGET            Default hdc -t target connect key
  OHOS_NDK              Used to locate ../toolchains/hdc if hdc is not in PATH
  OHOS_ARCH             Default target ABI
EOF
}

while [[ $# -gt 0 ]]; do
  case "$1" in
    --lib)
      LIB_PATH="${2:?--lib requires a value}"
      shift 2
      ;;
    --arch)
      ARCH="${2:?--arch requires a value}"
      shift 2
      ;;
    -t|--target)
      TARGET="${2:?--target requires a value}"
      shift 2
      ;;
    --remote-path)
      REMOTE_PATH="${2:?--remote-path requires a value}"
      shift 2
      ;;
    --unstripped)
      USE_UNSTRIPPED=1
      shift
      ;;
    --no-sw-sync)
      ENABLE_SW_SYNC=0
      shift
      ;;
    --restore)
      DO_RESTORE=1
      shift
      ;;
    --hdc)
      HDC_ARG="${2:?--hdc requires a value}"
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

detect_hdc() {
  local candidates=()
  if [[ -n "${HDC_ARG}" ]]; then
    candidates+=("${HDC_ARG}")
  fi
  if command -v hdc >/dev/null 2>&1; then
    candidates+=("$(command -v hdc)")
  fi
  if [[ -n "${OHOS_NDK:-}" ]]; then
    candidates+=("${OHOS_NDK}/../toolchains/hdc")
  fi
  if [[ -n "${OHOS_SDK_NATIVE:-}" ]]; then
    candidates+=("${OHOS_SDK_NATIVE}/../toolchains/hdc")
  fi
  if [[ -n "${OHOS_SDK_HOME:-}" ]]; then
    candidates+=("${OHOS_SDK_HOME}/toolchains/hdc" "${OHOS_SDK_HOME}/default/openharmony/toolchains/hdc")
  fi
  if [[ -n "${DEVECO_SDK_HOME:-}" ]]; then
    candidates+=("${DEVECO_SDK_HOME}/default/openharmony/toolchains/hdc" "${DEVECO_SDK_HOME}/toolchains/hdc")
  fi
  # Common macOS DevEco Studio and Linux CI / command-line-tools locations
  candidates+=(
    "/Applications/DevEco-Studio.app/Contents/sdk/default/openharmony/toolchains/hdc"
    "/opt/ohos-sdk/toolchains/hdc"
    "/opt/command-line-tools/sdk/default/openharmony/toolchains/hdc"
    "${HOME}/command-line-tools/sdk/default/openharmony/toolchains/hdc"
    "${HOME}/ohos-sdk/toolchains/hdc"
  )

  local bin
  for bin in "${candidates[@]}"; do
    if [[ -n "${bin}" && -x "${bin}" ]]; then
      echo "${bin}"
      return 0
    fi
  done
  return 1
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

default_remote_path() {
  case "$1" in
    armeabi-v7a) echo "/vendor/lib/chipsetsdk/libvk_swiftshader.so" ;;
    *)           echo "/vendor/lib64/chipsetsdk/libvk_swiftshader.so" ;;
  esac
}

if ! HDC_BIN="$(detect_hdc)"; then
  echo "Error: could not locate hdc." >&2
  echo "Add hdc to PATH, set HDC=/path/to/hdc, or pass --hdc <path>." >&2
  exit 1
fi

ARCH_SHORT="$(arch_short_name "${ARCH}")"
if [[ -z "${REMOTE_PATH}" ]]; then
  REMOTE_PATH="$(default_remote_path "${ARCH}")"
fi

run_hdc() {
  if [[ -n "${TARGET}" ]]; then
    "${HDC_BIN}" -t "${TARGET}" "$@"
  else
    "${HDC_BIN}" "$@"
  fi
}

# Verify target connectivity
TARGETS_RAW="$("${HDC_BIN}" list targets 2>/dev/null | tr -d '\r' | sed '/^$/d' | grep -v '^\[Empty\]$' || true)"
if [[ -z "${TARGETS_RAW}" ]]; then
  echo "Error: no connected hdc targets found." >&2
  exit 1
fi

if [[ -z "${TARGET}" ]]; then
  TARGET_COUNT="$(printf '%s\n' "${TARGETS_RAW}" | wc -l | tr -d ' ')"
  if [[ "${TARGET_COUNT}" -gt 1 ]]; then
    echo "Error: multiple hdc targets connected; specify one with --target <key>:" >&2
    printf '%s\n' "${TARGETS_RAW}" >&2
    exit 1
  fi
  TARGET="${TARGETS_RAW}"
fi

echo "==> SwiftShader OHOS Deploy"
echo "    hdc:    ${HDC_BIN}"
echo "    Target: ${TARGET}"
echo "    Remote: ${REMOTE_PATH}"

echo "==> Remounting /vendor read-write..."
run_hdc shell "mount -o remount,rw /vendor"

if [[ "${DO_RESTORE}" -eq 1 ]]; then
  echo "==> Restoring ${REMOTE_PATH}.bak -> ${REMOTE_PATH}..."
  run_hdc shell "if [ ! -f '${REMOTE_PATH}.bak' ]; then echo 'Error: backup ${REMOTE_PATH}.bak not found' >&2; exit 1; fi && cp '${REMOTE_PATH}.bak' '${REMOTE_PATH}.new' && mv '${REMOTE_PATH}.new' '${REMOTE_PATH}' && chmod 644 '${REMOTE_PATH}' && ls -lh '${REMOTE_PATH}'"
  exit 0
fi

if [[ -z "${LIB_PATH}" ]]; then
  DEFAULT_DIR="${REPO_ROOT}/build-ohos-${ARCH_SHORT}/OHOS"
  if [[ "${USE_UNSTRIPPED}" -eq 1 ]]; then
    LIB_PATH="${DEFAULT_DIR}/libvk_swiftshader.so"
  elif [[ -f "${DEFAULT_DIR}/libvk_swiftshader.stripped.so" ]]; then
    LIB_PATH="${DEFAULT_DIR}/libvk_swiftshader.stripped.so"
  else
    LIB_PATH="${DEFAULT_DIR}/libvk_swiftshader.so"
  fi
fi

if [[ ! -f "${LIB_PATH}" ]]; then
  echo "Error: library not found at ${LIB_PATH}" >&2
  echo "Run scripts/build-ohos.sh --arch ${ARCH} first, or pass --lib <path>." >&2
  exit 1
fi

echo "    Local:  ${LIB_PATH}"

# Preserve original ICD once as .bak if not already backed up
run_hdc shell "if [ -f '${REMOTE_PATH}' ] && [ ! -f '${REMOTE_PATH}.bak' ]; then cp '${REMOTE_PATH}' '${REMOTE_PATH}.bak' && echo 'Backed up original to ${REMOTE_PATH}.bak'; fi"

echo "==> Pushing ${LIB_PATH}..."
run_hdc file send "${LIB_PATH}" "${REMOTE_PATH}.new"

echo "==> Installing atomically..."
run_hdc shell "mv '${REMOTE_PATH}.new' '${REMOTE_PATH}' && chmod 644 '${REMOTE_PATH}' && ls -lh '${REMOTE_PATH}'"

if [[ "${ENABLE_SW_SYNC}" -eq 1 ]]; then
  run_hdc shell "if [ -e /sys/kernel/debug/sync/sw_sync ]; then chmod 666 /sys/kernel/debug/sync/sw_sync && ls -l /sys/kernel/debug/sync/sw_sync; else echo 'Note: /sys/kernel/debug/sync/sw_sync not present (SYNC_FD fallback will be used)'; fi"
fi

echo "==> Deploy complete."
