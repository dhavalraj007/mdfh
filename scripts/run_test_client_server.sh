PROJECT_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${PROJECT_ROOT}/build"
TEST_CLIENT_BIN="${BUILD_DIR}/client_test"

# Check if binary exists
if [ ! -f "${TEST_CLIENT_BIN}" ]; then
    echo "Error: Client binary not found. Please run ./scripts/build.sh first."
    exit 1
fi
#uses actual server bin , and test client bin
echo "Starting server..."
./run_server.sh &

sleep 2


echo "Starting Client Test..."
exec "${TEST_CLIENT_BIN}"

