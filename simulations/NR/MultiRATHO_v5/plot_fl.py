import pandas as pd
import matplotlib.pyplot as plt
from pathlib import Path
import sys

folder = "QTS-AS"
algorithm = "QTS-AS"

csv_file = "fl_rounds.csv"

df = pd.read_csv(csv_file)

# -------------------------------
# Models received each FL round
# -------------------------------
plt.figure(figsize=(8,5))

plt.plot(df["round"], df["numModels"],
         marker='o', linewidth=2)

plt.xlabel("FL Round")
plt.ylabel("Models Received")
plt.title(f"{algorithm} - Models Received per FL Round")
plt.grid(True)
plt.tight_layout()

plt.savefig("fl_models_per_round.png",
            dpi=300)

plt.close()

# -------------------------------
# Time each FL round completed
# -------------------------------
plt.figure(figsize=(8,5))

plt.plot(df["round"], df["time"],
         marker='o', linewidth=2)

plt.xlabel("FL Round")
plt.ylabel("Simulation Time (s)")
plt.title(f"{algorithm} - FL Round Completion Time")
plt.grid(True)
plt.tight_layout()

plt.savefig("fl_round_timing.png",
            dpi=300)

plt.close()

print("Finished plotting FL rounds.")