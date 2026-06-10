#!/bin/bash
set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"

cd "$PROJECT_ROOT"

echo "=== Running cpplint on src/ ==="
cpplint --recursive --exclude=src/include src/

echo "=== Running cpplint on tst/unit/ ==="
cpplint --recursive tst/unit/

echo "=== All lint checks passed ==="
