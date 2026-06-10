#!/bin/bash

# Run integration tests for valkey-datasketches
set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
SOURCE_DIR="${2:-$(cd "$SCRIPT_DIR/../.." && pwd)}"
BUILD_DIR="$SOURCE_DIR/build"

export MODULE_PATH="${MODULE_PATH:-$BUILD_DIR/src/libdatasketches.so}"
export SERVER_VERSION="${SERVER_VERSION:-unstable}"
export PYTHONPATH="${SCRIPT_DIR}/valkeytests:${SCRIPT_DIR}:${PYTHONPATH}"

# Run tests in parallel across workers. Override with PYTEST_WORKERS (e.g. 0 to disable).
PYTEST_WORKERS="${PYTEST_WORKERS:-auto}"

MODE="${1:-test}"

case "$MODE" in
    test)
        cd "$SCRIPT_DIR"
        if [ -n "$TEST_PATTERN" ]; then
            python -m pytest -v -n "$PYTEST_WORKERS" -k "$TEST_PATTERN" .
        else
            python -m pytest -v -n "$PYTEST_WORKERS" .
        fi
        ;;
    *)
        echo "Usage: run.sh [test]"
        exit 1
        ;;
esac
