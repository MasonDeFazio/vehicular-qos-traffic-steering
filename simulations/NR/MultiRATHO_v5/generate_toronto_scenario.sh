#!/usr/bin/env bash
set -euo pipefail

usage() {
    cat <<'USAGE'
Usage:
  ./generate_toronto_scenario.sh DENSITY [BASE_DENSITY]

Examples:
  ./generate_toronto_scenario.sh 100
  ./generate_toronto_scenario.sh 200 10

Default BASE_DENSITY: 10

Expected base files in the current directory:
  torontoMap2k2kv10.net.xml
  torontoMap2k2kv10.osm.xml
  torontoMap2k2kv10.poly.xml
  torontoMap2k2kv10.rou.xml
  torontoMap2k2kv10.sumo.cfg

Optional base file:
  torontoMap2k2kv10.launchd.xml

The .net.xml, .osm.xml, and .poly.xml files are copied because the map does
not change with vehicle density. A new deterministic .rou.xml, .sumo.cfg,
and .launchd.xml are generated with matching filenames.
USAGE
}

if [[ $# -lt 1 || $# -gt 2 ]]; then
    usage
    exit 1
fi

DENSITY="$1"
BASE_DENSITY="${2:-10}"

for value in "$DENSITY" "$BASE_DENSITY"; do
    if ! [[ "$value" =~ ^[1-9][0-9]*$ ]]; then
        echo "Error: density values must be positive integers." >&2
        exit 1
    fi
done

BASE_PREFIX="torontoMap2k2kv${BASE_DENSITY}"
OUT_PREFIX="torontoMap2k2kv${DENSITY}"

BASE_NET="${BASE_PREFIX}.net.xml"
BASE_OSM="${BASE_PREFIX}.osm"
BASE_POLY="${BASE_PREFIX}.poly.xml"
BASE_ROUTE="${BASE_PREFIX}.rou.xml"
BASE_CFG="${BASE_PREFIX}.sumo.cfg"
BASE_LAUNCHD="${BASE_PREFIX}.launchd.xml"

OUT_NET="${OUT_PREFIX}.net.xml"
OUT_OSM="${OUT_PREFIX}.osm"
OUT_POLY="${OUT_PREFIX}.poly.xml"
OUT_ROUTE="${OUT_PREFIX}.rou.xml"
OUT_CFG="${OUT_PREFIX}.sumo.cfg"
OUT_LAUNCHD="${OUT_PREFIX}.launchd.xml"

required=("$BASE_NET" "$BASE_OSM" "$BASE_POLY" "$BASE_ROUTE" "$BASE_CFG")
missing=()
for file in "${required[@]}"; do
    [[ -f "$file" ]] || missing+=("$file")
done

if (( ${#missing[@]} > 0 )); then
    echo "Error: required base files are missing:" >&2
    printf '  %s\n' "${missing[@]}" >&2
    echo >&2
    echo "Place this script beside the complete ${BASE_PREFIX} file set." >&2
    exit 1
fi

if [[ "$DENSITY" == "$BASE_DENSITY" ]]; then
    echo "Error: output density equals base density (${DENSITY})." >&2
    echo "Choose another density to avoid overwriting the template files." >&2
    exit 1
fi

for output in "$OUT_NET" "$OUT_OSM" "$OUT_POLY" "$OUT_ROUTE" "$OUT_CFG" "$OUT_LAUNCHD"; do
    if [[ -e "$output" ]]; then
        echo "Error: output already exists: $output" >&2
        echo "Move/delete it first to avoid accidental overwriting." >&2
        exit 1
    fi
done

# Map geometry does not depend on vehicle density.
cp -- "$BASE_NET" "$OUT_NET"
cp -- "$BASE_OSM" "$OUT_OSM"
cp -- "$BASE_POLY" "$OUT_POLY"

python3 - "$DENSITY" "$BASE_ROUTE" "$OUT_ROUTE" "$BASE_CFG" "$OUT_CFG" \
    "$BASE_PREFIX" "$OUT_PREFIX" <<'PY'
import copy
import sys
import xml.etree.ElementTree as ET
from pathlib import Path

(
    density_text,
    base_route_text,
    out_route_text,
    base_cfg_text,
    out_cfg_text,
    base_prefix,
    out_prefix,
) = sys.argv[1:]

density = int(density_text)
base_route = Path(base_route_text)
out_route = Path(out_route_text)
base_cfg = Path(base_cfg_text)
out_cfg = Path(out_cfg_text)

# -----------------------------
# Generate deterministic routes
# -----------------------------
try:
    route_tree = ET.parse(base_route)
except ET.ParseError as exc:
    raise SystemExit(f"Could not parse {base_route}: {exc}")

route_root = route_tree.getroot()
vtypes = [copy.deepcopy(elem) for elem in route_root.findall("vType")]

base_routes: list[str] = []
for route in route_root.findall("route"):
    edges = route.get("edges", "").strip()
    if edges:
        base_routes.append(edges)

if not base_routes:
    for vehicle in route_root.findall("vehicle"):
        inline_route = vehicle.find("route")
        if inline_route is not None:
            edges = inline_route.get("edges", "").strip()
            if edges:
                base_routes.append(edges)

if not base_routes:
    raise SystemExit(f"No usable routes found in {base_route}")

new_root = ET.Element(
    "routes",
    {
        "xmlns:xsi": "http://www.w3.org/2001/XMLSchema-instance",
        "xsi:noNamespaceSchemaLocation": "http://sumo.dlr.de/xsd/routes_file.xsd",
    },
)

if vtypes:
    for vtype in vtypes:
        vtype.set("sigma", "0")
        vtype.set("speedDev", "0")
        # Remove named colors that older SUMO route schemas may reject.
        vtype.attrib.pop("color", None)
        new_root.append(vtype)
else:
    ET.SubElement(
        new_root,
        "vType",
        {
            "id": "passenger",
            "vClass": "passenger",
            "accel": "1.5",
            "decel": "3.0",
            "sigma": "0",
            "length": "5.0",
            "minGap": "2.5",
            "maxSpeed": "13.89",
            "speedFactor": "1.0",
            "speedDev": "0",
        },
    )

vehicle_type = new_root.find("vType").get("id", "passenger")

# Spread all departures over 20 seconds. This is deterministic and reduces
# insertion failures at high densities compared with depart=0 for every car.
depart_window = 20.0
depart_step = depart_window / density

for i in range(density):
    route_id = f"trip-{i}"
    ET.SubElement(
        new_root,
        "route",
        {
            "id": route_id,
            "edges": base_routes[i % len(base_routes)],
        },
    )
    ET.SubElement(
        new_root,
        "vehicle",
        {
            "id": f"vehicle-{i}",
            "type": vehicle_type,
            "depart": f"{i * depart_step:.3f}",
            "departLane": "best",
            "departSpeed": "max",
            "route": route_id,
        },
    )

ET.indent(new_root, space="    ")
ET.ElementTree(new_root).write(out_route, encoding="UTF-8", xml_declaration=True)

# -----------------------------
# Rewrite the SUMO configuration
# -----------------------------
try:
    cfg_tree = ET.parse(base_cfg)
except ET.ParseError as exc:
    raise SystemExit(f"Could not parse {base_cfg}: {exc}")

cfg_root = cfg_tree.getroot()
input_elem = cfg_root.find("input")
if input_elem is None:
    input_elem = ET.SubElement(cfg_root, "input")

values = {
    "net-file": f"{out_prefix}.net.xml",
    "route-files": f"{out_prefix}.rou.xml",
    "additional-files": f"{out_prefix}.poly.xml",
}

for tag, value in values.items():
    elem = input_elem.find(tag)
    if elem is None:
        elem = ET.SubElement(input_elem, tag)
    elem.set("value", value)

ET.indent(cfg_root, space="    ")
ET.ElementTree(cfg_root).write(out_cfg, encoding="UTF-8", xml_declaration=True)

print(f"Generated {out_route} with {density} vehicles")
print(f"Reused {len(base_routes)} deterministic template routes")
print(f"Generated {out_cfg} with matching file references")
PY

# Prefer cloning a known-working launchd template when one exists. Otherwise,
# generate the normal Veins launch configuration used with sumo-launchd.py.
if [[ -f "$BASE_LAUNCHD" ]]; then
    sed "s/${BASE_PREFIX}/${OUT_PREFIX}/g" "$BASE_LAUNCHD" > "$OUT_LAUNCHD"
    echo "Generated $OUT_LAUNCHD from the working launchd template"
else
    cat > "$OUT_LAUNCHD" <<EOF_LAUNCHD
<?xml version="1.0"?>
<launch>
    <copy file="${OUT_NET}"/>
    <copy file="${OUT_ROUTE}"/>
    <copy file="${OUT_POLY}"/>
    <copy file="${OUT_CFG}"/>
    <basedir path="."/>
    <seed value="\${seed}"/>
    <configuration file="${OUT_CFG}"/>
</launch>
EOF_LAUNCHD
    echo "Generated $OUT_LAUNCHD using the standard Veins launch format"
fi

# Basic XML validation.
if command -v xmllint >/dev/null 2>&1; then
    for file in "$OUT_OSM" "$OUT_POLY" "$OUT_ROUTE" "$OUT_CFG" "$OUT_LAUNCHD"; do
        xmllint --noout "$file"
    done
    echo "XML validation passed"
fi

# Optional SUMO consistency check.
if command -v sumo >/dev/null 2>&1; then
    CHECK_LOG="${OUT_PREFIX}.check.log"
    if sumo -c "$OUT_CFG" --begin 0 --end 1 --no-step-log true \
        >"$CHECK_LOG" 2>&1; then
        rm -f "$CHECK_LOG"
        echo "SUMO configuration check passed"
    else
        echo "Warning: SUMO configuration check failed. See $CHECK_LOG" >&2
    fi
fi

echo
echo "Created complete scenario for density ${DENSITY}:"
printf '  %s\n' "$OUT_NET" "$OUT_OSM" "$OUT_POLY" "$OUT_ROUTE" "$OUT_CFG" "$OUT_LAUNCHD"
