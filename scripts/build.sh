#!/bin/bash
# RDJ generic build script


set -e  # Exit on error

# Colors for output
RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
NC='\033[0m' # No Color

echo -e "${GREEN}=== Building Market Data Feed Handler ===${NC}"

# Get the project root directory
PROJECT_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${PROJECT_ROOT}/build"

# Parse command line arguments
BUILD_TYPE="Release"
CLEAN_BUILD=false
VERBOSE=false

while [[ $# -gt 0 ]]; do
    case $1 in
        --debug)
            BUILD_TYPE="Debug"
            shift
            ;;
        --clean)
            CLEAN_BUILD=true
            shift
            ;;
        --verbose)
            VERBOSE=true
            shift
            ;;
        --help)
            echo "Usage: $0 [options]"
            echo "Options:"
            echo "  --debug     Build in Debug mode (default: Release)"
            echo "  --clean     Clean build directory before building"
            echo "  --verbose   Verbose build output"
            echo "  --help      Show this help message"
            exit 0
            ;;
        *)
            echo -e "${RED}Unknown option: $1${NC}"
            exit 1
            ;;
    esac
done

# Clean build directory if requested
if [ "$CLEAN_BUILD" = true ]; then
    echo -e "${YELLOW}Cleaning build directory...${NC}"
    rm -rf "${BUILD_DIR}"
fi

# Create build directory
mkdir -p "${BUILD_DIR}"
cd "${BUILD_DIR}"

# Configure
echo -e "${GREEN}Configuring CMake (${BUILD_TYPE})...${NC}"
cmake -DCMAKE_BUILD_TYPE="${BUILD_TYPE}" ..

# Build
echo -e "${GREEN}Building...${NC}"
if [ "$VERBOSE" = true ]; then
    cmake --build . -- -j$(nproc)
else
    cmake --build . -- -j$(nproc) 2>&1 | grep -v "Scanning dependencies"
fi

echo -e "${GREEN}Build completed successfully!${NC}"
echo -e "Executables:"
echo -e "  - ${BUILD_DIR}/exchange_simulator"
echo -e "  - ${BUILD_DIR}/feed_handler"
echo -e "  - ${BUILD_DIR}/client_test"


echo ""
echo -e "To run the server: ./scripts/run_server.sh"
echo -e "To run the client: ./scripts/run_client.sh"
echo -e "To run the client: ./scripts/run_test_client.sh"
echo -e "To run demo: ./scripts/run_demo.sh"
