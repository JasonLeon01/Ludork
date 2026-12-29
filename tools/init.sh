#!/usr/bin/env sh
set -eu

. "$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)/common.sh"
CPP_DIR=$(absolute_path "${1:-"$PROJECT_ROOT/Game"}")

sh "$TOOLS_DIR/setup_python.sh"
"$PROJECT_ROOT/.venv/bin/python" "$TOOLS_DIR/build_toolchain.py" editor-sdk
"$PROJECT_ROOT/.venv/bin/python" "$TOOLS_DIR/build_toolchain_bundle.py"
"$PROJECT_ROOT/.tools/Toolchain/ludork-toolchain" build sample-entry "$PROJECT_ROOT/Game"
"$(resolve_toolchain_directory)/ludork-toolchain" build dependencies "$CPP_DIR" --repository-root "$PROJECT_ROOT"
"$PROJECT_ROOT/.venv/bin/python" -B "$TOOLS_DIR/luasf/initialize.py" "$CPP_DIR"
echo "Toolchain and C++ dependencies are ready: $CPP_DIR"
