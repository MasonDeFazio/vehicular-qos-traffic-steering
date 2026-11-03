import os
import sys

import matplotlib.pyplot as plt

if "SUMO_HOME" not in os.environ:
    raise RuntimeError("SUMO_HOME is not set.")

sys.path.append(os.path.join(os.environ["SUMO_HOME"], "tools"))

import sumolib


if len(sys.argv) < 2:
    print("Usage: python3 plot_towers_on_map.py <network.net.xml>")
    sys.exit(1)

net_file = sys.argv[1]
net = sumolib.net.readNet(net_file)

towers = [
    ("eNodeB1",  "4G",  500, 1000),
    ("gNodeB11", "5G",  500,  500),
    ("gNodeB12", "5G",  500, 1500),

    ("eNodeB2",  "4G", 1500, 1000),
    ("gNodeB21", "5G", 1500,  500),
    ("gNodeB22", "5G", 1500, 1500),
]

plt.figure(figsize=(12, 10))

# Draw every SUMO edge
for edge in net.getEdges():
    for lane in edge.getLanes():
        shape = lane.getShape()

        if len(shape) < 2:
            continue

        x_values = [point[0] for point in shape]
        y_values = [point[1] for point in shape]

        plt.plot(
            x_values,
            y_values,
            linewidth=0.5,
            alpha=0.5,
            zorder=1,
        )

# Draw towers
for rat, marker in [("4G", "s"), ("5G", "^")]:
    selected = [tower for tower in towers if tower[1] == rat]

    plt.scatter(
        [tower[2] for tower in selected],
        [tower[3] for tower in selected],
        marker=marker,
        s=180,
        label=f"{rat} towers",
        zorder=3,
    )

for name, rat, x, y in towers:
    plt.annotate(
        name,
        (x, y),
        xytext=(6, 6),
        textcoords="offset points",
        zorder=4,
    )

plt.xlabel("SUMO X coordinate (m)")
plt.ylabel("SUMO Y coordinate (m)")
plt.title("SUMO Road Network and Tower Positions")
plt.axis("equal")
plt.legend()
plt.tight_layout()
plt.savefig(f"{net_file}_towers_on_sumo_map.png", dpi=300)
plt.show()