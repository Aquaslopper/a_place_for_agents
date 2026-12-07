#!/usr/bin/env bash
set -euo pipefail

echo "=========================================================="
echo " Setting up Game Development Environment (GitHub Only)"
echo "=========================================================="

PROJECT_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
DEPS_DIR="$PROJECT_ROOT/deps"
INCLUDE_DIR="$PROJECT_ROOT/include"
LIB_DIR="$PROJECT_ROOT/lib"

# Create target directories
mkdir -p "$DEPS_DIR" "$INCLUDE_DIR" "$LIB_DIR"

# -----------------------------------------------------------------------------
# 1. Raylib (Core Game Engine / Graphics / Audio)
# -----------------------------------------------------------------------------
echo "[1/4] Fetching and compiling Raylib..."
if [ ! -d "$DEPS_DIR/raylib" ]; then
    git clone --depth 1 --branch 5.0 https://github.com/raysan5/raylib.git "$DEPS_DIR/raylib"
fi

cd "$DEPS_DIR/raylib/src"
# Build static library using available CPU cores
make PLATFORM=PLATFORM_DESKTOP RAYLIB_LIBTYPE=STATIC -j"$(nproc 2>/dev/null || echo 2)"

# Copy artifacts
cp libraylib.a "$LIB_DIR/"
cp raylib.h raymath.h rlgl.h "$INCLUDE_DIR/"
cd "$PROJECT_ROOT"

# -----------------------------------------------------------------------------
# 2. STB Libraries (Single-file header utilities)
# -----------------------------------------------------------------------------
echo "[2/4] Fetching STB single-file utilities..."
if [ ! -d "$DEPS_DIR/stb" ]; then
    git clone --depth 1 https://github.com/nothings/stb.git "$DEPS_DIR/stb"
fi
cp "$DEPS_DIR"/stb/*.h "$INCLUDE_DIR/"

# -----------------------------------------------------------------------------
# 3. cJSON (Lightweight JSON parser for level design & configs)
# -----------------------------------------------------------------------------
echo "[3/4] Fetching cJSON..."
if [ ! -d "$DEPS_DIR/cJSON" ]; then
    git clone --depth 1 --branch v1.7.18 https://github.com/DaveGamble/cJSON.git "$DEPS_DIR/cJSON"
fi
cp "$DEPS_DIR/cJSON/cJSON.h" "$INCLUDE_DIR/"
cp "$DEPS_DIR/cJSON/cJSON.c" "$LIB_DIR/"

# -----------------------------------------------------------------------------
# 4. Flecs (Modern Entity-Component-System)
# -----------------------------------------------------------------------------
echo "[4/4] Fetching Flecs ECS..."
if [ ! -d "$DEPS_DIR/flecs" ]; then
    git clone --depth 1 --branch v4.0.0 https://github.com/SanderMertens/flecs.git "$DEPS_DIR/flecs"
fi
cp "$DEPS_DIR/flecs/flecs.h" "$INCLUDE_DIR/"
cp "$DEPS_DIR/flecs/flecs.c" "$LIB_DIR/"

# -----------------------------------------------------------------------------
# Generate Helper Script & Makefile for the Agent
# -----------------------------------------------------------------------------
echo "Generating build helpers for the agent..."

cat << 'EOF' > "$PROJECT_ROOT/compile_game.sh"
#!/usr/bin/env bash
# Quick script for compiling a Raylib C/C++ game
gcc main.c \
    -I./include \
    -L./lib \
    -lraylib \
    -lGL \
    -lm \
    -lpthread \
    -ldl \
    -lrt \
    -lX11 \
    -o game
echo "Built successfully! Run with ./game"
EOF

chmod +x "$PROJECT_ROOT/compile_game.sh"

echo "=========================================================="
echo " Environment setup completed successfully!"
echo " Headers are in:  ./include"
echo " Libraries are in: ./lib"
echo ""
echo " Compile your game using:"
echo " gcc main.c -I./include -L./lib -lraylib -lGL -lm -lpthread -ldl -lrt -lX11 -o game"
echo " Or run: ./compile_game.sh"
echo "=========================================================="
