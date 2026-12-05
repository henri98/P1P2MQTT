#!/bin/sh
# Run the C++ unit tests of the p1p2monitor component, the ESPHome way: script/cpp_unit_test.py builds the
# GoogleTest files in tests/components/p1p2monitor/ with the host platform and runs them.
# Everything runs in the ESPHome Docker container, so you need only Docker.
#
# Usage: esphome/tests/run_tests.sh   (from any directory)

set -e

ESPHOME_IMAGE="ghcr.io/esphome/esphome:2026.11.1"
REPO="$(cd "$(dirname "$0")/../.." && pwd)"

# The container has the ESPHome script/ folder, but not its tests/ folder. Mount ours there (it has the same
# layout, with copies of main.cpp and testing_helpers.py), and mount the component next to the built-in
# components, so that the script finds both.
# The container runs as root. At the end, give the build files (tests/components/.esphome and .gitignore)
# back to the user who runs this script.
exec docker run --rm \
  -e PYTHONDONTWRITEBYTECODE=1 \
  -e HOST_UID="$(id -u)" -e HOST_GID="$(id -g)" \
  -v "$REPO/esphome/components/p1p2monitor":/esphome/esphome/components/p1p2monitor:ro \
  -v "$REPO/esphome/tests":/esphome/tests \
  -v esphome-cache:/cache \
  -w /esphome \
  --entrypoint sh \
  "$ESPHOME_IMAGE" -c '
    python3 script/cpp_unit_test.py p1p2monitor
    rc=$?
    chown -R "$HOST_UID:$HOST_GID" tests/components
    exit $rc'
