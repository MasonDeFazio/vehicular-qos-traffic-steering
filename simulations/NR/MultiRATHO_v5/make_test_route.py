import sys
import xml.etree.ElementTree as ET


if len(sys.argv) != 4:
    print(
        "Usage: python3 make_test_route.py "
        "<input.rou.xml> <output.rou.xml> <num_vehicles>"
    )
    sys.exit(1)


INPUT = sys.argv[1]
OUTPUT = sys.argv[2]
NUM_VEHICLES = int(sys.argv[3])


tree = ET.parse(INPUT)
root = tree.getroot()

vehicles = root.findall("vehicle")

if len(vehicles) < NUM_VEHICLES:
    raise RuntimeError(
        f"Only {len(vehicles)} valid vehicles found, "
        f"but {NUM_VEHICLES} are required."
    )


# --------------------------------------------------
# Keep exactly the requested number of vehicles
# --------------------------------------------------

keep = vehicles[:NUM_VEHICLES]


# Remove all existing vehicles
for vehicle in vehicles:
    root.remove(vehicle)


# --------------------------------------------------
# Re-add vehicles with controlled IDs/departure times
# --------------------------------------------------

for i, vehicle in enumerate(keep):

    vehicle.set(
        "id",
        f"vehicle-{i}"
    )

    # Match your existing departure pattern:
    # vehicle 0   -> 0.00
    # vehicle 1   -> 0.01
    # ...
    # vehicle 99  -> 0.99
    vehicle.set(
        "depart",
        f"{i * 0.01:.2f}"
    )

    root.append(vehicle)


tree.write(
    OUTPUT,
    encoding="UTF-8",
    xml_declaration=True
)


print()
print(f"Created: {OUTPUT}")
print(f"Vehicles: {NUM_VEHICLES}")
print(
    f"Departures: 0.00 - "
    f"{(NUM_VEHICLES - 1) * 0.01:.2f} s"
)
