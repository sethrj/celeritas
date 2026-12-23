# Copyright Celeritas contributors: see top-level COPYRIGHT file for details
# SPDX-License-Identifier: (Apache-2.0 OR MIT)
"""Common helpers for ORANGE user rendering scripts."""

import json
import sys


def load_json(filename):
    """Load JSON from a filename, or from stdin for ``-``."""
    if filename == "-":
        return json.load(sys.stdin)
    with open(filename) as f:
        return json.load(f)


def load_volume_names(filename):
    """Load optional volume-name data from a JSON file."""
    if filename is None:
        return None
    data = load_json(filename)
    if isinstance(data, list):
        return data
    if isinstance(data, dict) and "volumes" in data:
        return data
    raise RuntimeError("Unknown volume-name format")


def make_volume_formatter(volumes):
    """Create a formatter for implementation or canonical volume metadata."""
    if isinstance(volumes, list):
        return lambda i, label: volumes[i] if i < len(volumes) else label

    if isinstance(volumes, dict):
        impl_names = volumes.get("impl_volumes")
        if impl_names:
            return lambda i, label: impl_names[i] if i < len(impl_names) else label

        entries = volumes.get("volumes")
        if entries:

            def format_canonical_volume(i, label):
                if i == 0:
                    return label
                if i > len(entries):
                    return label
                name = entries[i - 1]
                if i < len(entries):
                    return f"{name} (V{i - 1}/VI{i})"
                return f"{name} (V{i - 1}/VI0)"

            return format_canonical_volume

    return lambda i, label: label


def get_orange_output(data, key):
    """Get an output section from app or orange-stats JSON."""
    if "internal" in data:
        orange = data["internal"]["orange"]
    elif "orange_stats" in data:
        orange = data["orange_stats"]
    elif key == "bvh_metadata" and "structure" in data:
        return data
    else:
        raise RuntimeError("Unknown format for input JSON file")

    if key not in orange:
        raise RuntimeError(f"Missing {key} in input JSON file")
    return orange[key]


def find_embedded(structure, root_id):
    """Find universes reachable from a root universe."""
    result = set()
    stack = [root_id]
    while stack:
        uid = stack.pop()
        if uid not in result:
            result.add(uid)
            stack.extend(d[1] for d in structure[uid]["daughters"])
    return result
