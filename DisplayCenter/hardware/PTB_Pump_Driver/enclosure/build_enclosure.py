"""Build the PTB Pump Driver shell and cover with CadQuery 2.8."""

import argparse
from pathlib import Path

import cadquery as cq


# Altium STEP coordinates, in millimetres. The PCB component plane is Z=0.
PCB_CENTER = (109.0, 79.5)
PCB_THICKNESS = 1.6  # Fabricated PTB board, measured from the component plane toward the cover.
PUMP_CENTER = (95.0, 76.0)
PUMP_HOLE_SPACING = 48.5
PUMP_PLATE_Z = 40.0
JACK_Y = 76.0
WIDTH, LENGTH = 73.2, 92.8
WALL = 2.0
CORNER_RADIUS = 3.0
REAR_SEAM_Z = -5.0
COVER_THICKNESS = 2.0
COVER_SCREWS = ((75.3, 45.0), (142.7, 45.0), (75.3, 112.0), (142.7, 112.0))


def box(width, length, height, x, y, z):
    return cq.Solid.makeBox(width, length, height, (x - width / 2, y - length / 2, z))


def cylinder(diameter, height, x, y, z):
    return cq.Solid.makeCylinder(diameter / 2, height, (x, y, z))


def body_blank(width, length, height, radius, z):
    x, y = PCB_CENTER
    return (
        cq.Workplane(obj=box(width, length, height, x, y, z))
        .edges("|Z")
        .fillet(radius)
        .val()
    )


def build_shell():
    inner_roof = PUMP_PLATE_Z - WALL
    shell = body_blank(WIDTH, LENGTH, PUMP_PLATE_Z - REAR_SEAM_Z, CORNER_RADIUS, REAR_SEAM_Z)
    shell = cq.Workplane(obj=shell).faces(">Z").edges().chamfer(1.3).val()
    cavity = body_blank(
        WIDTH - 2 * WALL, LENGTH - 2 * WALL, inner_roof - REAR_SEAM_Z + 1,
        CORNER_RADIUS - WALL, REAR_SEAM_Z - 1,
    )
    shell = shell.cut(cavity)

    for x, y in COVER_SCREWS:
        boss = cylinder(4.7, inner_roof - REAR_SEAM_Z + 1, x, y, REAR_SEAM_Z)
        shell = shell.fuse(boss).cut(cylinder(1.65, 5.6, x, y, REAR_SEAM_Z - 0.1))

    x, y = PUMP_CENTER
    shell = shell.cut(cylinder(31.0, WALL + 2, x, y, inner_roof - 1))
    for offset in (-PUMP_HOLE_SPACING / 2, PUMP_HOLE_SPACING / 2):
        shell = shell.cut(cylinder(3.4, WALL + 2, x, y + offset, inner_roof - 1))

    # J1 sits entirely inboard of this wall, so the PCB can slide in past a closed port.
    outer_x = PCB_CENTER[0] + WIDTH / 2
    jack_opening = cq.Solid.makeCylinder(8.0, WALL + 2, (outer_x - WALL - 1, JACK_Y, 5.5), (1, 0, 0))
    lead_in = cq.Solid.makeCone(8.0, 8.5, 0.5, (outer_x - 0.5, JACK_Y, 5.5), (1, 0, 0))
    return shell.cut(jack_opening, lead_in).clean()


def build_cover():
    bottom = REAR_SEAM_Z - COVER_THICKNESS
    cover = body_blank(WIDTH, LENGTH, COVER_THICKNESS, CORNER_RADIUS, bottom)
    # Keep a flat rim outside the four countersinks.
    cover = cq.Workplane(obj=cover).faces("<Z").edges().chamfer(0.4).val()

    # The two tabs locate the cover inside the shell with 0.35 mm clearance at each end.
    for y in (35.95, 123.05):
        tab = box(25.0, 1.0, 1.35, PCB_CENTER[0], y, REAR_SEAM_Z - 0.1)
        cover = cover.fuse(tab)

    for x, y in COVER_SCREWS:
        through = cylinder(2.35, COVER_THICKNESS + 0.2, x, y, bottom - 0.1)
        recess = cq.Solid.makeCone(2.2, 1.175, 1.025, (x, y, bottom))
        cover = cover.cut(through, recess)
    return cover.clean()


def read_step_parts(path):
    from OCP.IFSelect import IFSelect_RetDone
    from OCP.STEPCAFControl import STEPCAFControl_Reader
    from OCP.TCollection import TCollection_ExtendedString
    from OCP.TDataStd import TDataStd_Name
    from OCP.TDF import TDF_Label, TDF_LabelSequence
    from OCP.TDocStd import TDocStd_Document
    from OCP.XCAFDoc import XCAFDoc_DocumentTool

    doc = TDocStd_Document(TCollection_ExtendedString("MDTV-XCAF"))
    reader = STEPCAFControl_Reader()
    reader.SetNameMode(True)
    if reader.ReadFile(str(path)) != IFSelect_RetDone or not reader.Transfer(doc):
        raise ValueError(f"Could not read assembly STEP {path}")
    shapes = XCAFDoc_DocumentTool.ShapeTool_s(doc.Main())
    roots = TDF_LabelSequence()
    shapes.GetFreeShapes(roots)
    if roots.Length() != 1:
        raise ValueError("Expected one PCB assembly at the root of the STEP")
    components = TDF_LabelSequence()
    shapes.GetComponents_s(roots.Value(1), components)
    parts = {}
    for index in range(1, components.Length() + 1):
        component = components.Value(index)
        referred = TDF_Label()
        name = TDataStd_Name()
        if shapes.GetReferredShape_s(component, referred) and referred.FindAttribute(TDataStd_Name.GetID_s(), name):
            parts[name.Get().ToExtString()] = cq.Shape.cast(shapes.GetShape_s(component))
    return parts


def intersection_volume(left, right):
    lb, rb = left.BoundingBox(), right.BoundingBox()
    if any(
        getattr(lb, axis + "max") <= getattr(rb, axis + "min")
        or getattr(rb, axis + "max") <= getattr(lb, axis + "min")
        for axis in "xyz"
    ):
        return 0.0
    return sum(solid.Volume() for solid in left.intersect(right).Solids())


def verify_fit(board_step, shell, cover):
    parts = read_step_parts(board_step)
    expected = {"Board", "J1", "M1", "U1", "C5"}
    if not expected <= parts.keys():
        raise ValueError(f"Assembly STEP lacks {', '.join(sorted(expected - parts.keys()))}")
    pcb = parts["Board"].BoundingBox()
    jack = parts["J1"].BoundingBox()
    datums = (pcb.xmin, pcb.xmax, pcb.ymin, pcb.ymax, jack.xmax, (jack.ymin + jack.ymax) / 2)
    reference = (78.0, 140.0, 36.0, 123.0, 139.45, JACK_Y)
    if any(abs(actual - nominal) > 0.05 for actual, nominal in zip(datums, reference)):
        raise ValueError("Board edges or jack position differ from the enclosure reference STEP")
    # The enclosure clears the entire rectangular laminate envelope, including the notch area.
    parts["Board"] = box(pcb.xlen, pcb.ylen, PCB_THICKNESS, *PCB_CENTER, -PCB_THICKNESS)
    for name, part in parts.items():
        if name == "M1":
            # Altium represents the no-case installation with 40 mm hex standoffs.
            # The shell replaces their top 2 mm. Check the actual 38 mm stack.
            x, y = PUMP_CENTER
            for offset in (-PUMP_HOLE_SPACING / 2, PUMP_HOLE_SPACING / 2):
                end = box(7.0, 7.0, WALL, x, y + offset, PUMP_PLATE_Z - WALL)
                part = part.cut(end)
        for enclosure_name, enclosure in (("shell", shell), ("cover", cover)):
            overlap = intersection_volume(part, enclosure)
            if overlap > 0.01:
                raise ValueError(f"{name} overlaps the {enclosure_name} by {overlap:.3f} mm^3")

    if intersection_volume(shell, cover) > 0.01:
        raise ValueError("The shell and cover overlap")

    # Check the route past the wall for a nominal 15 mm barrel-plug boot.
    boot = cq.Solid.makeCylinder(7.5, 12, (139.45, JACK_Y, 5.5), (1, 0, 0))
    if intersection_volume(boot, shell) > 0.01 or intersection_volume(boot, cover) > 0.01:
        raise ValueError("The jack opening obstructs the plug boot")

    for name in ("Board", "M1", "J1", "C5", "U1"):
        bounds = parts[name].BoundingBox()
        print(f"{name}: X {bounds.xmin:.2f}..{bounds.xmax:.2f}, "
              f"Y {bounds.ymin:.2f}..{bounds.ymax:.2f}, Z {bounds.zmin:.2f}..{bounds.zmax:.2f}")
    print(f"Fit check passed for {len(parts)} STEP assembly groups and a 15 mm plug boot.")


def export_parts(output, shell, cover):
    output.mkdir(parents=True, exist_ok=True)
    cx, cy = PCB_CENTER
    for name, part, print_shape in (
        ("shell", shell, shell.rotate((cx, cy, 0), (cx + 1, cy, 0), 180)
         .translate((-cx, -cy, PUMP_PLATE_Z))),
        ("cover", cover, cover.translate((-cx, -cy, COVER_THICKNESS - REAR_SEAM_Z))),
    ):
        stem = output / f"PTB_Pump_Driver_{name}"
        cq.exporters.export(part, str(stem.with_suffix(".step")))
        cq.exporters.export(print_shape, str(stem.with_suffix(".stl")), tolerance=0.05, angularTolerance=0.1)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--board-step", type=Path, help="Altium assembled STEP to use for interference checks")
    parser.add_argument("--output", type=Path, default=Path(__file__).resolve().parent / "output")
    args = parser.parse_args()

    shell, cover = build_shell(), build_cover()
    for name, part in (("shell", shell), ("cover", cover)):
        if len(part.Solids()) != 1 or not part.isValid():
            raise ValueError(f"The {name} must be one valid solid")
    if args.board_step:
        verify_fit(args.board_step, shell, cover)
    export_parts(args.output, shell, cover)


if __name__ == "__main__":
    main()
