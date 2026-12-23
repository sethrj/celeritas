#!/usr/bin/env python3
# Copyright Celeritas contributors: see top-level COPYRIGHT file for details
# SPDX-License-Identifier: (Apache-2.0 OR MIT)
"""
Convert BVH structure metadata within a JSON file to GraphViz .dot files.

Behavior:

1. ``-u/--universe``: write a DOT file for selected universe IDs,
2. ``-a/--all``: write a DOT file for all universes,
3. Neither ``-u/--universe`` nor ``-a/--all``: print univers-wise diagnostics
   only.

For a single universe, ``-o/--output`` is the output filename (with ``.dot``
added if needed). For multiple universes, it is a filename prefix, or a
directory if it ends with ``/``.

.. example::

    # Write one universe
    ./orange-bvh-to-dot.py out.json -u 0 -o universe.dot

    # Write selected universes using a filename prefix
    ./orange-bvh-to-dot.py out.json -u 0 3 -o bvh_

    # Write all universes to a directory
    ./orange-bvh-to-dot.py out.json --all -o bvh/

    # Print diagnostics only
    ./orange-bvh-to-dot.py out.json
"""

import json
import sys
from pathlib import Path
from textwrap import dedent

# Fill colors by internal-node plane relationship and leaf type
_FILL_COLORS = {
    "disparate": "#90fc94",
    "slight": "#fcf290",
    "medium": "#fcd690",
    "large": "#fcb090",
    "complete": "#fc9090",
    "leaf": "lightgray",
}

_SLIGHT_REL = 1e-2
_MEDIUM_REL = 1e-1
_COMPLETE_REL = 1 - 1e-2

# Outline colors by partition axis (x/y/z)
_AXIS_COLORS = {
    "x": "darkred",
    "y": "darkgreen",
    "z": "blue",
}


def fill_node(overlap):
    """
    Determine what fill color to use based on overlap fraction.
    """
    if overlap == 0.0:
        return _FILL_COLORS["disparate"]
    elif overlap < _SLIGHT_REL:
        return _FILL_COLORS["slight"]
    elif overlap < _MEDIUM_REL:
        return _FILL_COLORS["medium"]
    elif overlap < _COMPLETE_REL:
        return _FILL_COLORS["large"]
    else:
        return _FILL_COLORS["complete"]


def calc_overlap(bbox_a, bbox_b):
    """Calculate the fraction of the smaller bbox's volume that overlaps with
    the larger bbox.
    """
    (a_lo, a_hi) = bbox_a
    (b_lo, b_hi) = bbox_b

    overlap_vol = 1.0
    for i in range(3):
        lo = max(a_lo[i], b_lo[i])
        hi = min(a_hi[i], b_hi[i])
        if hi <= lo:
            # Bounding boxes do not overlap
            return 0.0
        overlap_vol *= hi - lo

    def calc_volume(lo, hi):
        return (hi[0] - lo[0]) * (hi[1] - lo[1]) * (hi[2] - lo[2])

    vol_a = calc_volume(a_lo, a_hi)
    vol_b = calc_volume(b_lo, b_hi)

    return overlap_vol / min(vol_a, vol_b)


def load_volume_names(filename):
    if filename is None:
        return None
    with open(filename) as f:
        data = json.load(f)
    if isinstance(data, list):
        return data
    if isinstance(data, dict):
        if "volumes" in data:
            return data
    raise RuntimeError("Unknown volume-name format")


def format_volume_label(volume_names, volume_id):
    name = None
    if isinstance(volume_names, list) and volume_id < len(volume_names):
        name = volume_names[volume_id]
    elif isinstance(volume_names, dict):
        impl_names = volume_names.get("impl_volumes")
        if impl_names and volume_id < len(impl_names):
            name = impl_names[volume_id]
        else:
            entries = volume_names.get("volumes")
            if volume_id == 0:
                name = None
            elif entries and volume_id <= len(entries):
                name = entries[volume_id - 1]
                if volume_id < len(entries):
                    name += f" (V{volume_id - 1}/VI{volume_id})"
                else:
                    name += f" (V{volume_id - 1}/VI0)"
    if name:
        if name:
            if " (" in name:
                return name
            return f"{name} (V{volume_id})"
    return f"vol={volume_id}"


def dump_dot(universe_id, tree, out, volume_names=None):

    def format_bbox(bbox):
        return "".join(
            f"{axis}: [{lo:.3g}, {hi:.3g}]\\l"
            for axis, lo, hi in zip("xyz", bbox[0], bbox[1])
        )

    def child_node_ids(child_index):
        child = tree[child_index]
        if child[0] == "l":
            return [f"n{child_index}_v{index}" for index in range(len(child[1]))]
        return [f"n{child_index}_split"]

    out.write(
        dedent(f"""\
        strict digraph "bvh_{universe_id}" {{
          rankdir=LR
          node [shape=box style=filled]
        """)
    )

    for i, node in enumerate(tree):
        if node[0] == "i":
            axis, children, bboxes = node[1:]
            lo_bbox, hi_bbox = bboxes
            overlap = calc_overlap(lo_bbox, hi_bbox)
            axis_color = _AXIS_COLORS.get(axis, "black")

            out.write(
                f'  n{i}_split [label="axis: {axis}\\loverlap: '
                f'{100 * overlap:.1f}%\\l" fillcolor="{fill_node(overlap)}" '
                f'color="{axis_color}" penwidth=3]\n'
            )
            for side, bbox in zip(("lo", "hi"), bboxes):
                out.write(
                    f'  n{i}_{side} [label="{side} bbox:\\l{format_bbox(bbox)}" '
                    f'fillcolor="{_FILL_COLORS["leaf"]}"]\n'
                )
        else:
            assert node[0] == "l"
            for primitive_index, volume_id in enumerate(node[1]):
                out.write(
                    f'  n{i}_v{primitive_index} [label="{format_volume_label(volume_names, volume_id)}" '
                    f'fillcolor="{_FILL_COLORS["leaf"]}"]\n'
                )

    for i, node in enumerate(tree):
        if node[0] != "i":
            continue
        _, children, _ = node[1:]
        for side, child_index in zip(("lo", "hi"), children):
            bbox_node_id = f"n{i}_{side}"
            out.write(f'  n{i}_split -> {bbox_node_id} [label="{side}"]\n')
            for child_node_id in child_node_ids(child_index):
                out.write(f"  {bbox_node_id} -> {child_node_id}\n")

    out.write("}\n")


def write_diagnostic(outfile, bvh_data):
    depth = bvh_data["depth"]
    nvol = bvh_data["num_finite_bboxes"]
    ninf = bvh_data["num_infinite_bboxes"]

    template = "{:>8} {:>8} {:>8} {:>8}\n"
    out = template.format("uid", "depth", "num_vols", "num_inf")

    for i in range(len(depth)):
        out += template.format(i, depth[i], nvol[i], ninf[i])

    outfile.write(out)


def run(args):
    with open(args.input) as f:
        data = json.load(f)

    volume_names = load_volume_names(args.volumes)

    if "internal" in data:
        print("Assuming app output was given rather than ORANGE output")
        bvh_data = data["internal"]["orange"]["bvh_metadata"]
    elif "orange_stats" in data:
        print("Assuming orange stats output")
        bvh_data = data["orange_stats"]["bvh_metadata"]
    elif "structure" in data:
        print("Assuming raw bvh output output")
        bvh_data = data
    else:
        raise RuntimeError("Unknown format for input JSON file")

    if args.universe:
        uids = args.universe
    elif args.all:
        uids = list(range(len(bvh_data["structure"])))
    else:
        write_diagnostic(sys.stdout, bvh_data)
        return

    def make_output_path():
        if args.output is None:
            return lambda uid: Path.cwd() / f"bvh_{uid}.dot"
        elif len(uids) == 1:
            output_name = str(args.output)
            if output_name.endswith("/"):
                raise ValueError("Output must be a filename for a single universe")
            if not output_name.endswith(".dot"):
                output_name += ".dot"
            return lambda uid: Path(output_name)
        elif str(args.output).endswith("/"):
            return lambda uid: Path(args.output) / f"{uid}.dot"
        else:
            return lambda uid: Path(f"{args.output}{uid}.dot")

    output_path = make_output_path()
    for uid in uids:
        with open(output_path(uid), "w") as out:
            dump_dot(uid, bvh_data["structure"][uid]["tree"], out, volume_names)


def main():
    import argparse

    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "input",
        default=None,
        help="Input JSON filename (default: stdin)",
    )
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument(
        "-u",
        "--universe",
        nargs="+",
        type=int,
        default=None,
        help="Universe ID(s) to export as DOT",
    )
    mode.add_argument(
        "-a",
        "--all",
        action="store_true",
        help="Export DOT for all universes",
    )
    parser.add_argument(
        "-o",
        "--output",
        default=None,
        help="Output filename (one universe), prefix (multiple), or directory ending in / (default: ./bvh_<uid>.dot)",
    )
    parser.add_argument(
        "-v",
        "--volumes",
        default=None,
        help="Optional JSON volume-name listing",
    )

    run(parser.parse_args())


if __name__ == "__main__":
    main()
