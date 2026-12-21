#!/usr/bin/env bash
# Host unit tests (Ceedling, 32-bit). Run from the repository root.
set -euo pipefail
cd "$(dirname "$0")/.."
ceedling clobber test:all
