#!/usr/bin/env bash
# Import check of the runtime library for one configuration
# usage: build.sh <board> <source: local|fetch> <wifi: ON|OFF>
set -euo pipefail

board=$1
source=$2
wifi=$3
build_dir=build/${board}_${source}

extra=()
if [ "${source}" = "fetch" ]; then
    extra=(-DCI_LIBRARY_SOURCE=fetch -DCI_LIBRARY_REPO=file://${GITHUB_WORKSPACE} -DCI_LIBRARY_TAG=${GITHUB_SHA})
fi

cmake -S .github/ci -B "${build_dir}" -G Ninja \
    -DPICO_BOARD="${board}" \
    -DCI_ENABLE_WIFI="${wifi}" \
    "${extra[@]}"
cmake --build "${build_dir}" -- -k 0
