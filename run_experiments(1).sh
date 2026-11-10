#!/bin/bash

# --------------------------------------------------
# Build Simu5G
# --------------------------------------------------

cd ~/Research/Project_MultiRAT_TS_USRA/simu5G || exit 1

source setenv

echo "Building Simu5G..."
make MODE=release all || exit 1

# --------------------------------------------------
# Run simulations
# --------------------------------------------------

cd simulations/NR/MultiRATHO_v5 || exit 1

for config in Cologne-QTS-AS Cologne-QTS-AS-FL Cologne-QTS-AS-AAW Cologne-QTS-AS-WS-FL Cologne-QTS-AS-WS-AAW
do
    echo
    echo "========================================"
    echo "Running configuration: $config"
    echo "========================================"

    ./run \
        -u Cmdenv \
        -c "$config" \
        -n ".:../..:../../../src:../../../../inet4.4/src:../../../../veins-veins-5.2/src/veins:../../../../veins_inet/src/veins_inet" \
        -l "../../../../veins-veins-5.2/out/clang-release/src/veins" \
        -l "../../../../veins_inet/out/clang-release/src/veins_inet" \
        omnetpp.ini

    echo "Finished $config"
done

echo
echo "All simulations completed."
