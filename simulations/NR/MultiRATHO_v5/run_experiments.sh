#!/bin/bash
set -euo pipefail

# Project layout on the VM
PROJECT_ROOT="$HOME/Research/Project_MultiRAT_TS_USRA"
SIMU5G_ROOT="$PROJECT_ROOT/simu5G"

# Build Simu5G
cd "$SIMU5G_ROOT"
source ./setenv -f

# Locate the built libraries (prefer the src/ copies used by the existing setup).
for lib in \
    "$PROJECT_ROOT/inet4.4/src/libINET.so" \
    "$PROJECT_ROOT/veins_inet/src/libveins_inet.so"; do
    if [[ ! -f "$lib" ]]; then
        echo "ERROR: Missing library: $lib" >&2
        exit 1
    fi
done

VEINS_LIB_DIR=""
for candidate in \
    "$PROJECT_ROOT/veins-veins-5.2/src" \
    "$PROJECT_ROOT/veins-veins-5.2/out/clang-release/src" \
    "$PROJECT_ROOT/veins-veins-5.2/out/gcc-release/src"; do
    if [[ -f "$candidate/libveins.so" ]]; then
        VEINS_LIB_DIR="$candidate"
        break
    fi
done
if [[ -z "$VEINS_LIB_DIR" ]]; then
    echo "ERROR: Cannot locate libveins.so in the Veins project." >&2
    exit 1
fi

export LD_LIBRARY_PATH="$PROJECT_ROOT/inet4.4/src:$PROJECT_ROOT/veins_inet/src:$VEINS_LIB_DIR:${LD_LIBRARY_PATH:-}"

echo "Building Simu5G..."
make MODE=release all

# Fail early if shared libraries cannot be resolved.
if ldd src/libsimu5g.so | grep 'not found'; then
    echo "ERROR: Missing Simu5G shared-library dependencies." >&2
    exit 1
fi

# Run simulations
cd simulations/NR/MultiRATHO_v5

for config in \
    Cologne-QTS-AS-FedPAW \
    Cologne-QTS-AS-FL; do
    echo
    echo "========================================"
    echo "Running configuration: $config"
    echo "========================================"

    if ! ./run \
        -u Cmdenv \
        -c "$config" \
        -n ".:../..:../../../src:../../../../inet4.4/src:../../../../veins-veins-5.2/src/veins:../../../../veins_inet/src/veins_inet" \
        -l "../../../../veins-veins-5.2/out/clang-release/src/veins" \
        -l "../../../../veins_inet/out/clang-release/src/veins_inet" \
        omnetpp.ini; then
        echo "ERROR: Simulation $config failed." >&2
        exit 1
    fi

    echo "Finished $config"
done

echo
echo "All simulations completed."
