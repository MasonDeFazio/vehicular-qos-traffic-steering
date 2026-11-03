#!/usr/bin/env python3
"""
Compare one ToS class between Cologne and Toronto using:
  - network-condition CSVs: time,tos,latency,pdr,load
  - reward CSVs: time,tos,...,reward

The script recursively searches each folder for:
  *_net_cond_*.csv
  *_network_condition_*.csv
  *_reward_stats_*.csv

Example:
    python3 compare_tos_metrics.py \
        results/cologne/QTS-AS-FL/10 \
        results/toronto/QTS-AS/10 \
        --tos 1 \
        --output results/tos1_comparison

Optional RAT filter:
    python3 compare_tos_metrics.py ... --rat 0
"""

import argparse
from pathlib import Path
import sys

import matplotlib.pyplot as plt
import pandas as pd


NETWORK_PATTERNS = (
    "*_net_cond_*.csv",
    "*_network_condition_*.csv",
    "*net*cond*.csv",
)

REWARD_PATTERNS = (
    "*_reward_stats_*.csv",
    "*reward*stats*.csv",
)


def find_files(folder: Path, patterns: tuple[str, ...]) -> list[Path]:
    """Recursively find files while removing duplicates."""
    files: set[Path] = set()

    for pattern in patterns:
        files.update(folder.rglob(pattern))

    return sorted(path for path in files if path.is_file())


def read_matching_rows(
    files: list[Path],
    required_columns: set[str],
    tos: int,
    rat: int | None = None,
) -> pd.DataFrame:
    """Read and concatenate rows matching the requested ToS and optional RAT."""
    frames: list[pd.DataFrame] = []

    for file in files:
        try:
            df = pd.read_csv(file)
        except Exception as exc:
            print(f"Warning: could not read {file}: {exc}", file=sys.stderr)
            continue

        # Normalize column names while preserving the original data.
        df.columns = [str(column).strip() for column in df.columns]

        missing = required_columns.difference(df.columns)
        if missing:
            print(
                f"Warning: skipping {file}; missing columns: "
                f"{', '.join(sorted(missing))}",
                file=sys.stderr,
            )
            continue

        # Convert fields needed for filtering/calculation.
        df["tos"] = pd.to_numeric(df["tos"], errors="coerce")
        matching = df[df["tos"] == tos].copy()

        if rat is not None:
            if "rat" not in matching.columns:
                print(
                    f"Warning: skipping RAT filter for {file}; no 'rat' column",
                    file=sys.stderr,
                )
                continue

            matching["rat"] = pd.to_numeric(matching["rat"], errors="coerce")
            matching = matching[matching["rat"] == rat]

        if matching.empty:
            continue

        matching["sourceFile"] = str(file)
        frames.append(matching)

    if not frames:
        return pd.DataFrame()

    return pd.concat(frames, ignore_index=True)


def summarize_network(df: pd.DataFrame, city: str) -> list[dict]:
    rows: list[dict] = []

    for metric in ("latency", "pdr", "load"):
        values = pd.to_numeric(df[metric], errors="coerce").dropna()

        rows.append(
            {
                "city": city,
                "metric": metric,
                "mean": values.mean(),
                "std": values.std(),
                "median": values.median(),
                "minimum": values.min(),
                "maximum": values.max(),
                "samples": len(values),
            }
        )

    return rows


def summarize_reward(df: pd.DataFrame, city: str) -> dict:
    values = pd.to_numeric(df["reward"], errors="coerce").dropna()

    return {
        "city": city,
        "metric": "reward",
        "mean": values.mean(),
        "std": values.std(),
        "median": values.median(),
        "minimum": values.min(),
        "maximum": values.max(),
        "samples": len(values),
    }


def save_metric_plot(
    summary: pd.DataFrame,
    metric: str,
    tos: int,
    output_folder: Path,
) -> None:
    metric_rows = (
        summary[summary["metric"] == metric]
        .set_index("city")
        .reindex(["Cologne", "Toronto"])
    )

    if metric_rows["mean"].isna().any():
        print(f"Warning: cannot plot {metric}; missing values", file=sys.stderr)
        return

    means = metric_rows["mean"]
    errors = metric_rows["std"].fillna(0.0)

    fig, ax = plt.subplots(figsize=(7, 5))
    ax.bar(means.index, means.values, yerr=errors.values, capsize=6)

    labels = {
        "latency": "Latency (s)",
        "pdr": "Packet Delivery Ratio",
        "load": "Load",
        "reward": "Reward",
    }

    ax.set_ylabel(labels[metric])
    ax.set_title(f"ToS {tos}: Average {labels[metric]}")
    ax.grid(axis="y", alpha=0.3)

    for index, value in enumerate(means.values):
        ax.text(
            index,
            value,
            f"{value:.4f}",
            ha="center",
            va="bottom" if value >= 0 else "top",
        )

    fig.tight_layout()
    output_file = output_folder / f"tos_{tos}_{metric}_comparison.png"
    fig.savefig(output_file, dpi=300)
    plt.close(fig)

    print(f"Saved {output_file}")


def main() -> None:
    parser = argparse.ArgumentParser(
        description="Compare Cologne and Toronto metrics for one ToS class."
    )
    parser.add_argument(
        "cologne_folder",
        type=Path,
        help="Folder containing Cologne CSV files",
    )
    parser.add_argument(
        "toronto_folder",
        type=Path,
        help="Folder containing Toronto CSV files",
    )
    parser.add_argument(
        "--tos",
        type=int,
        default=1,
        help="ToS class to compare; default: 1",
    )
    parser.add_argument(
        "--rat",
        type=int,
        default=None,
        help="Optional RAT filter, such as 0 or 1",
    )
    parser.add_argument(
        "--output",
        type=Path,
        default=Path("tos_comparison"),
        help="Output folder; default: tos_comparison",
    )

    args = parser.parse_args()

    for folder_name, folder in (
        ("Cologne", args.cologne_folder),
        ("Toronto", args.toronto_folder),
    ):
        if not folder.exists():
            parser.error(f"{folder_name} folder does not exist: {folder}")

    args.output.mkdir(parents=True, exist_ok=True)

    cologne_network_files = find_files(args.cologne_folder, NETWORK_PATTERNS)
    toronto_network_files = find_files(args.toronto_folder, NETWORK_PATTERNS)
    cologne_reward_files = find_files(args.cologne_folder, REWARD_PATTERNS)
    toronto_reward_files = find_files(args.toronto_folder, REWARD_PATTERNS)

    print(f"Cologne network files: {len(cologne_network_files)}")
    print(f"Toronto network files: {len(toronto_network_files)}")
    print(f"Cologne reward files: {len(cologne_reward_files)}")
    print(f"Toronto reward files: {len(toronto_reward_files)}")

    cologne_network = read_matching_rows(
        cologne_network_files,
        {"tos", "latency", "pdr", "load"},
        args.tos,
        args.rat,
    )
    toronto_network = read_matching_rows(
        toronto_network_files,
        {"tos", "latency", "pdr", "load"},
        args.tos,
        args.rat,
    )
    cologne_reward = read_matching_rows(
        cologne_reward_files,
        {"tos", "reward"},
        args.tos,
    )
    toronto_reward = read_matching_rows(
        toronto_reward_files,
        {"tos", "reward"},
        args.tos,
    )

    if cologne_network.empty:
        raise RuntimeError("No matching Cologne network-condition rows found.")
    if toronto_network.empty:
        raise RuntimeError("No matching Toronto network-condition rows found.")
    if cologne_reward.empty:
        raise RuntimeError("No matching Cologne reward rows found.")
    if toronto_reward.empty:
        raise RuntimeError("No matching Toronto reward rows found.")

    summary_rows: list[dict] = []
    summary_rows.extend(summarize_network(cologne_network, "Cologne"))
    summary_rows.extend(summarize_network(toronto_network, "Toronto"))
    summary_rows.append(summarize_reward(cologne_reward, "Cologne"))
    summary_rows.append(summarize_reward(toronto_reward, "Toronto"))

    summary = pd.DataFrame(summary_rows)

    summary_file = args.output / f"tos_{args.tos}_comparison_summary.csv"
    summary.to_csv(summary_file, index=False)

    display_columns = [
        "city",
        "metric",
        "mean",
        "std",
        "median",
        "minimum",
        "maximum",
        "samples",
    ]

    print()
    print(summary[display_columns].to_string(index=False))
    print()
    print(f"Saved {summary_file}")

    for metric in ("latency", "pdr", "load", "reward"):
        save_metric_plot(summary, metric, args.tos, args.output)


if __name__ == "__main__":
    try:
        main()
    except Exception as exc:
        print(f"Error: {exc}", file=sys.stderr)
        sys.exit(1)
