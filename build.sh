#!/usr/bin/env bash
set -euo pipefail

echo "=========================================================="
echo " Setting up Game Development Environment (Sandbox Mode)"
echo "=========================================================="

PROJECT_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
DEPS_DIR="$PROJECT_ROOT/deps"
INCLUDE_DIR="$PROJECT_ROOT/include"
LIB_DIR="$PROJECT_ROOT/lib"

mkdir -p "$DEPS_DIR" "$INCLUDE_DIR" "$LIB_DIR"

# -----------------------------------------------------------------------------
# 1. Raylib Headers (No compilation needed — provides full Raylib API)
# -----------------------------------------------------------------------------
echo "[1/4] Fetching Raylib headers..."
if [ ! -d "$DEPS_DIR/raylib" ]; then
    git clone --depth 1 --branch 5.0 https://github.com/raysan5/raylib.git "$DEPS_DIR/raylib"
fi

# Copy API headers directly so agent code can include and syntax-check Raylib
cp "$DEPS_DIR/raylib/src/raylib.h" "$INCLUDE_DIR/"
cp "$DEPS_DIR/raylib/src/raymath.h" "$INCLUDE_DIR/"
cp "$DEPS_DIR/raylib/src/rlgl.h" "$INCLUDE_DIR/"

# -----------------------------------------------------------------------------
# 2. STB Single-File Libraries (Image loading/saving, perlin noise, fonts)
# -----------------------------------------------------------------------------
echo "[2/4] Fetching STB utilities..."
if [ ! -d "$DEPS_DIR/stb" ]; then
    git clone --depth 1 https://github.com/nothings/stb.git "$DEPS_DIR/stb"
fi
cp "$DEPS_DIR"/stb/*.h "$INCLUDE_DIR/"

# -----------------------------------------------------------------------------
# 3. cJSON (Data serialization for game state, cards, and levels)
# -----------------------------------------------------------------------------
echo "[3/4] Fetching cJSON..."
if [ ! -d "$DEPS_DIR/cJSON" ]; then
    git clone --depth 1 --branch v1.7.18 https://github.com/DaveGamble/cJSON.git "$DEPS_DIR/cJSON"
fi
cp "$DEPS_DIR/cJSON/cJSON.h" "$INCLUDE_DIR/"
cp "$DEPS_DIR/cJSON/cJSON.c" "$LIB_DIR/"

# -----------------------------------------------------------------------------
# 4. Flecs (Entity-Component-System framework)
# -----------------------------------------------------------------------------
echo "[4/4] Fetching Flecs ECS..."
if [ ! -d "$DEPS_DIR/flecs" ]; then
    git clone --depth 1 --branch v4.0.0 https://github.com/SanderMertens/flecs.git "$DEPS_DIR/flecs"
fi
cp "$DEPS_DIR/flecs/flecs.h" "$INCLUDE_DIR/"
cp "$DEPS_DIR/flecs/flecs.c" "$LIB_DIR/"

# -----------------------------------------------------------------------------
# Generate Agent Helper Tools
# -----------------------------------------------------------------------------
echo "Generating helper scripts..."

# Syntax check script for Raylib source files (No X11 / GPU required)
cat << 'EOF' > "$PROJECT_ROOT/check_syntax.sh"
#!/usr/bin/env bash
# Verifies C code against Raylib headers without linking to missing GPU drivers
gcc -fsyntax-only -I./include "$@"
echo "Syntax check passed: $@"
EOF
chmod +x "$PROJECT_ROOT/check_syntax.sh"

# Script to build and run headless logic/unit tests
cat << 'EOF' > "$PROJECT_ROOT/build_tests.sh"
#!/usr/bin/env bash
set -e
# Compiles game logic tests (pure C, runs headlessly in sandbox)
gcc test_game.c ./lib/cJSON.c -I./include -lm -o run_tests
./run_tests
EOF
chmod +x "$PROJECT_ROOT/build_tests.sh"

echo "=========================================================="
echo " Setup complete!"
echo " Headers are located in: ./include"
echo ""
echo " For the Agent:"
echo " - Raylib syntax checking: ./check_syntax.sh main.c"
echo " - Run logic unit tests:  ./build_tests.sh"
echo "=========================================================="
