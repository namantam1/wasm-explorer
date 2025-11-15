#!/bin/bash
# Build script for wasm2js web interface

set -e

# Get the script's directory
SCRIPT_DIR="$( cd "$( dirname "${BASH_SOURCE[0]}" )" && pwd )"
cd "$SCRIPT_DIR"

echo "=========================================="
echo "Building wasm2js Web Interface"
echo "=========================================="

# Check if emscripten is available
if ! command -v emcc &> /dev/null; then
    echo "Error: emcc (Emscripten compiler) not found!"
    echo "Please install Emscripten: https://emscripten.org/docs/getting_started/downloads.html"
    echo "Or activate emsdk: source /path/to/emsdk/emsdk_env.sh"
    exit 1
fi

echo "✓ Emscripten found: $(emcc --version | head -n 1)"

# Create build directory
BINARYEN_PATH="../third_party/binaryen"
BUILD_DIR="../build/binaryen"
WEBAPP_DIR="../src/wasm"

echo ""
echo "Creating build directory..."
mkdir -p "$BUILD_DIR"
mkdir -p "$WEBAPP_DIR"
cd "$BUILD_DIR"

# Configure with CMake for Emscripten
echo ""
echo "Configuring CMake for Emscripten..."
emcmake cmake ../../third_party/binaryen \
    -DCMAKE_BUILD_TYPE=Release \
    -DBUILD_TESTS=OFF \
    -DBUILD_TOOLS=OFF \
    -DCMAKE_CXX_FLAGS="-fexceptions" \
    || { echo "CMake configuration failed"; exit 1; }

# Build the binaryen library
echo ""
echo "Building binaryen library..."
emmake make -j$(nproc) binaryen || { echo "Library build failed"; exit 1; }

# Build the web interface
echo ""
echo "Building wasm2js web interface..."

cd ..

# Compile the web interface with emscripten
emcc -O3 \
    --bind \
    -std=c++17 \
    -fexceptions \
    -s WASM=1 \
    -s ALLOW_MEMORY_GROWTH=1 \
    -s MODULARIZE=1 \
    -s EXPORT_ES6=1 \
    -s EXPORT_NAME="createWasm2JSModule" \
    -s ENVIRONMENT=web \
    -s EXPORTED_RUNTIME_METHODS='["ccall","cwrap"]' \
    -s DISABLE_EXCEPTION_CATCHING=0 \
    -s STACK_SIZE=5MB \
    -s INITIAL_MEMORY=64MB \
    -s MAXIMUM_MEMORY=512MB \
    -I ${BINARYEN_PATH}/src \
    -I ${BINARYEN_PATH}/third_party/llvm-project/include \
    ../lib/wasm2js.cpp \
    "$BUILD_DIR"/lib/libbinaryen.a \
    -o "$WEBAPP_DIR"/wasm2js-web.js \
    || { echo "Emscripten compilation failed"; exit 1; }

echo ""
echo "=========================================="
echo "✓ Build successful!"
echo "=========================================="
echo ""
echo "Output files created in $WEBAPP_DIR/:"
echo "  - wasm2js-web.js"
echo "  - wasm2js-web.wasm"
echo "  - index.html"
echo ""
echo "To test the webapp:"
echo "  cd $WEBAPP_DIR"
echo "  python3 -m http.server 8000"
echo "  Then open http://localhost:8000 in your browser"
echo ""
