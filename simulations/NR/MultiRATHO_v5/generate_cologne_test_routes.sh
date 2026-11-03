#!/bin/bash

set -e

# ============================================================
# Cologne test-route generator
# Generates test files for densities 200 through 1000
# ============================================================

DENSITIES=(200 300 400 500 600 700 800 900 1000)

TEST_SEED=54321

PERIOD=0.01
MIN_DISTANCE=500

# Generate this many candidates relative to target density.
# 1.5 means:
#   200 vehicles -> initially try ~300 candidates
#   1000 vehicles -> initially try ~1500 candidates
CANDIDATE_MULTIPLIER=1.5


echo "============================================"
echo " Cologne Test Route Generator"
echo "============================================"
echo


for DENSITY in "${DENSITIES[@]}"
do
    echo
    echo "============================================"
    echo " Processing density: $DENSITY"
    echo "============================================"

    NET_FILE="cologneMap2k2kv${DENSITY}.net.xml"

    ORIGINAL_SUMO="cologneMap2k2kv${DENSITY}.sumo.cfg"
    TEST_SUMO="cologneMap2k2kv${DENSITY}_test.sumo.cfg"

    ORIGINAL_LAUNCHD="cologneMap2k2kv${DENSITY}.launchd.xml"
    TEST_LAUNCHD="cologneMap2k2kv${DENSITY}_test.launchd.xml"

    TEMP_ROUTE="cologne_test_temp_v${DENSITY}.rou.xml"
    TEST_ROUTE="cologneMap2k2kv${DENSITY}_test.rou.xml"


    # --------------------------------------------------------
    # Check required source files
    # --------------------------------------------------------

    if [ ! -f "$NET_FILE" ]; then
        echo "ERROR: Missing network file:"
        echo "  $NET_FILE"
        exit 1
    fi

    if [ ! -f "$ORIGINAL_SUMO" ]; then
        echo "ERROR: Missing SUMO config:"
        echo "  $ORIGINAL_SUMO"
        exit 1
    fi

    if [ ! -f "$ORIGINAL_LAUNCHD" ]; then
        echo "ERROR: Missing launchd config:"
        echo "  $ORIGINAL_LAUNCHD"
        exit 1
    fi


    # --------------------------------------------------------
    # Generate enough candidate vehicles
    # --------------------------------------------------------

    CANDIDATES=$(awk \
        "BEGIN {printf \"%d\", $DENSITY * $CANDIDATE_MULTIPLIER}")

    while true
    do
        # With period = 0.01:
        #
        # 300 candidates -> end = 3.00
        # 450 candidates -> end = 4.50
        #
        END_TIME=$(awk \
            "BEGIN {printf \"%.2f\", $CANDIDATES * $PERIOD}")

        echo
        echo "Generating approximately $CANDIDATES candidates..."
        echo "SUMO generation end time: $END_TIME s"

        rm -f "$TEMP_ROUTE"

        python3 "$SUMO_HOME/tools/randomTrips.py" \
            -n "$NET_FILE" \
            --seed "$TEST_SEED" \
            --begin 0 \
            --end "$END_TIME" \
            --period "$PERIOD" \
            --min-distance "$MIN_DISTANCE" \
            --validate \
            --route-file "$TEMP_ROUTE"

        VALID_COUNT=$(grep -c "<vehicle " "$TEMP_ROUTE" || true)

        echo
        echo "Valid vehicles generated: $VALID_COUNT"
        echo "Required vehicles:        $DENSITY"

        if [ "$VALID_COUNT" -ge "$DENSITY" ]; then
            echo "Enough valid routes."
            break
        fi

        echo
        echo "Not enough valid routes."
        echo "Increasing candidate count and retrying..."

        # Increase candidate pool by another 50%
        CANDIDATES=$(awk \
            "BEGIN {printf \"%d\", $CANDIDATES * 1.5}")
    done


    # --------------------------------------------------------
    # Keep exactly DENSITY vehicles
    # --------------------------------------------------------

    echo
    echo "Creating final $TEST_ROUTE..."

    python3 - "$TEMP_ROUTE" "$TEST_ROUTE" "$DENSITY" <<'PYTHON'
import sys
import xml.etree.ElementTree as ET

input_file = sys.argv[1]
output_file = sys.argv[2]
num_vehicles = int(sys.argv[3])

tree = ET.parse(input_file)
root = tree.getroot()

vehicles = root.findall("vehicle")

if len(vehicles) < num_vehicles:
    raise RuntimeError(
        f"Only {len(vehicles)} valid vehicles available, "
        f"but {num_vehicles} were requested."
    )

# Keep exactly the requested number
keep = vehicles[:num_vehicles]

# Remove all vehicles currently in XML
for vehicle in vehicles:
    root.remove(vehicle)

# Re-add selected vehicles with normalized IDs and departures
for i, vehicle in enumerate(keep):

    vehicle.set(
        "id",
        f"vehicle-{i}"
    )

    vehicle.set(
        "depart",
        f"{i * 0.01:.2f}"
    )

    root.append(vehicle)

tree.write(
    output_file,
    encoding="UTF-8",
    xml_declaration=True
)

print(
    f"Created {output_file} "
    f"with exactly {num_vehicles} vehicles."
)

print(
    f"Departure range: "
    f"0.00 - {(num_vehicles - 1) * 0.01:.2f} s"
)
PYTHON


    # --------------------------------------------------------
    # Verify vehicle count
    # --------------------------------------------------------

    FINAL_COUNT=$(grep -c "<vehicle " "$TEST_ROUTE" || true)

    if [ "$FINAL_COUNT" -ne "$DENSITY" ]; then
        echo "ERROR:"
        echo "Expected $DENSITY vehicles but found $FINAL_COUNT."
        exit 1
    fi

    echo "Verified: $FINAL_COUNT vehicles."


    # --------------------------------------------------------
    # Create test SUMO configuration
    # --------------------------------------------------------

    echo
    echo "Creating $TEST_SUMO..."

    cp "$ORIGINAL_SUMO" "$TEST_SUMO"

    # Replace original route filename with test route filename.
    sed -i \
        "s|cologneMap2k2kv${DENSITY}\.rou\.xml|cologneMap2k2kv${DENSITY}_test.rou.xml|g" \
        "$TEST_SUMO"


    # --------------------------------------------------------
    # Create test launchd configuration
    # --------------------------------------------------------

    echo "Creating $TEST_LAUNCHD..."

    cp "$ORIGINAL_LAUNCHD" "$TEST_LAUNCHD"

    # Point launchd at test SUMO config.
    sed -i \
        "s|cologneMap2k2kv${DENSITY}\.sumo\.cfg|cologneMap2k2kv${DENSITY}_test.sumo.cfg|g" \
        "$TEST_LAUNCHD"
        
    # Point launchd at test route file.
    sed -i \
        "s|cologneMap2k2kv${DENSITY}\.rou\.xml|cologneMap2k2kv${DENSITY}_test.rou.xml|g" \
        "$TEST_LAUNCHD"


    # --------------------------------------------------------
    # Clean temporary route
    # --------------------------------------------------------

    rm -f "$TEMP_ROUTE"


    # --------------------------------------------------------
    # Summary
    # --------------------------------------------------------

    echo
    echo "Density $DENSITY complete:"
    echo "  $TEST_ROUTE"
    echo "  $TEST_SUMO"
    echo "  $TEST_LAUNCHD"

done


echo
echo "============================================"
echo " ALL TEST ROUTES COMPLETE"
echo "============================================"
