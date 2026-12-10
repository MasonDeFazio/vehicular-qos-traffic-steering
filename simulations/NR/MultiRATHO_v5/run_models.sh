#!/usr/bin/env bash

set -o pipefail

cd ~/Research/Project_MultiRAT_TS_USRA/simu5G || exit 1
source setenv

echo "========================================"
echo "Building project..."
echo "========================================"

make MODE=release all

if [ $? -ne 0 ]; then
    echo "Build failed."
    read -r -p "Press Enter to exit..."
    exit 1
fi

cd simulations/NR/MultiRATHO_v5 || exit 1

CONFIGS=(
    # "Cologne-TSMD-AS"
    # "Cologne-NR-G"
    # "Cologne-QTS-AS"
    # "Cologne-QTS-AS-FL"
    "Cologne-QTS-AS-FedPAW"
    # "Toronto-QTS-AS"
    # "Toronto-QTS-AS-FL"
    # "Toronto-TO-FL-FR"
    # "Toronto-TO-FL-FT"
)

NED_PATH=".:../..:../../../src:../../../../inet4.4/src:../../../../veins-veins-5.2/src/veins:../../../../veins_inet/src/veins_inet"

VEINS_LIB="../../../../veins-veins-5.2/out/clang-release/src/veins"
VEINS_INET_LIB="../../../../veins_inet/out/clang-release/src/veins_inet"

for CONFIG in "${CONFIGS[@]}"; do
    echo
    echo "========================================"
    echo "Running: $CONFIG"
    echo "========================================"

    LOG_FILE="${CONFIG}_runtime.log"

    ./run \
        -u Cmdenv \
        -c "$CONFIG" \
        -n "$NED_PATH" \
        -l "$VEINS_LIB" \
        -l "$VEINS_INET_LIB" \
        omnetpp.ini \
        2>&1 | tee "$LOG_FILE"

    RUN_STATUS=${PIPESTATUS[0]}

    if [ "$RUN_STATUS" -ne 0 ]; then
        echo
        echo "Error: $CONFIG failed with status $RUN_STATUS."
        echo "Log saved to: $LOG_FILE"
        read -r -p "Press Enter to exit..."
        exit "$RUN_STATUS"
    fi

    echo "Finished $CONFIG"
done

echo
echo "All models finished successfully."
