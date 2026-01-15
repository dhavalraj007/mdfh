#!/bin/bash
# RDJ generic build script

# Run the Exchange Simulator (Server)

# Get the project root directory
PROJECT_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${PROJECT_ROOT}/build"
SERVER_BIN="${BUILD_DIR}/exchange_simulator"

# Check if binary exists
if [ ! -f "${SERVER_BIN}" ]; then
    echo "Error: Server binary not found. Please run ./scripts/build.sh first."
    exit 1
fi

# Default arguments
PORT=9876
SYMBOLS=100
TICK_RATE=100000

# Parse command line arguments
while [[ $# -gt 0 ]]; do
    case $1 in
        --port)
            PORT="$2"
            shift 2
            ;;
        --symbols)
            SYMBOLS="$2"
            shift 2
            ;;
        --tick-rate)
            TICK_RATE="$2"
            shift 2
            ;;
        --help)
            echo "Usage: $0 [options]"
            echo "Options:"
            echo "  --port <port>       Server port (default: 9876)"
            echo "  --symbols <num>     Number of symbols (default: 100)"
            echo "  --tick-rate <rate>  Ticks per second (default: 10000)"
            echo "  --help              Show this help message"
            exit 0
            ;;
        *)
            echo "Unknown option: $1"
            echo "Use --help for usage information"
            exit 1
            ;;
    esac
done

echo "Starting Exchange Simulator..."
echo "  Port: ${PORT}"
echo "  Symbols: ${SYMBOLS}"
echo "  Tick Rate: ${TICK_RATE} ticks/sec"
echo ""

# Run the server
exec "${SERVER_BIN}" --port "${PORT}" --symbols "${SYMBOLS}" --tick-rate "${TICK_RATE}"
