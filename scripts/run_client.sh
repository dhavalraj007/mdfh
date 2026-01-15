#!/bin/bash
# RDJ generic build script

# Run the Feed Handler (Client)

# Get the project root directory
PROJECT_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${PROJECT_ROOT}/build"
CLIENT_BIN="${BUILD_DIR}/feed_handler"

# Check if binary exists
if [ ! -f "${CLIENT_BIN}" ]; then
    echo "Error: Client binary not found. Please run ./scripts/build.sh first."
    exit 1
fi

# Default arguments
HOST="localhost"
PORT=9876
SYMBOLS=500

# Parse command line arguments
while [[ $# -gt 0 ]]; do
    case $1 in
        --host)
            HOST="$2"
            shift 2
            ;;
        --port)
            PORT="$2"
            shift 2
            ;;
        --symbols)
            SYMBOLS="$2"
            shift 2
            ;;
        --help)
            echo "Usage: $0 [options]"
            echo "Options:"
            echo "  --host <host>       Server hostname (default: localhost)"
            echo "  --port <port>       Server port (default: 9876)"
            echo "  --symbols <num>     Number of symbols (default: 500)"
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

echo "Starting Feed Handler..."
echo "  Server: ${HOST}:${PORT}"
echo "  Symbols: ${SYMBOLS}"
echo ""

# Run the client
exec "${CLIENT_BIN}" --host "${HOST}" --port "${PORT}" --symbols "${SYMBOLS}" 