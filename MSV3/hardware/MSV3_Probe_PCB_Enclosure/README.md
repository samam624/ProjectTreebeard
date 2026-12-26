# MSV3 probe enclosure and adjustable solar mount

This is the seventh prototype for `MSV3_Probe_PCB.step`. It encloses only the
upper electronics section; the long pointed capacitive probe remains exposed.
The case follows the PCB head, snaps together externally, pinches the PCB before
gluing, and supports a movable solar-panel carrier on two side arms. The USB-C
opening is intentionally removed in this revision.

## PCB thickness correction and retention

The Altium STEP represents the board as 1.81224174 mm thick. This design uses
the real JLCPCB thickness of **1.60 mm**, with the STEP's top surface kept at
Z = 0.

The block-like internal pads have been removed. Two continuous base shelves and
two matching lid compression rails now run along component-free PCB edge
margins. The lid rails apply **0.12 mm vertical interference** when snapped
closed. Lower side guides leave 0.05 mm nominal lateral clearance, preventing
the PCB from drifting sideways. The shelves reach only 0.15 mm onto the board,
and validation reports no component collision.

## Waterproof-oriented closure

The former open probe throat is now a solid end wall. The enclosure split runs
through the PCB thickness, so the tapered probe opening is divided between the
base and lid: lay the PCB into the base, then install the lid to pinch around
the probe. The opening has 0.20 mm XY and 0.15 mm Z clearance for epoxy or
outdoor polyurethane adhesive. The USB-C wall is closed, the pivot insert
pockets are blind, and the two enclosure wire entries are only 1.6 mm. After
final soldering, bond the probe slot, wire entries, and full snap seam.

## Solar-panel assembly

- Nominal panel size: **30 mm wide x 54 mm tall** (portrait)
- Front panel recess: **30.4 x 54.4 mm x 1.6 mm deep**
- Lightweight tray body: 36 x 60 x 3.0 mm
- Closed rear wall: 1.4 mm thick except for the two wire passages
- Two panel wire holes: 2.2 mm diameter, both inside the recess near its top
  and bottom ends
- Case wire entry: two 1.6 mm holes through the positive-X wall—the left side
  when viewed from the enclosure back with the probe pointing downward. PCB
  inspection confirms this wall is opposite the USB receptacle.
- Matching back-view-left arm route: 2.6 mm wide x 0.55 mm deep open channel
- Water-status LED window: restored V1 teardrop through the base back at
  X=0.0, Y=139.5 mm, directly over underside LED D2
- Enclosure pivots: centered at the former USB-C side-opening position
- Panel pivots: centered vertically on the solar-panel carrier
- Folded position: panel tray is parallel above the enclosure
- Two roof-clearing pivot arms, 36 mm center-to-center and only 1.6 mm thick
- The 36 mm spacing is the rounded practical minimum: the limiting rear roof
  corner is 32.23 mm from the pivot, leaving approximately 0.77 mm clearance
  after allowing for the arm's 3 mm rounded end
- Arm holes: 2.4 mm M2 clearance
- Enclosure and frame insert pockets: 2.9 mm diameter x 3.2 mm deep
- Axial printing clearance between each arm and pivot boss: 0.25 mm

Use four short M2 heat-set inserts and approximately M2 x 5-6 mm screws: two at the brain
enclosure and two at the panel carrier. Tighten them enough to hold the selected
solar angle by friction. The enclosure-side bosses are part of the base, so the
panel load does not pull on the removable snap lid. Fill both 1.6 mm side wire
entries with adhesive after the leads are soldered.

## Ready-to-use files

The `output` directory contains:

- `MSV3_brain_enclosure_assembly.step` - all five parts in the folded position
- `MSV3_brain_enclosure_exploded.step` - separated inspection view
- `MSV3_brain_enclosure_base.step` and `MSV3_brain_enclosure_lid.step`
- `MSV3_solar_arm_left.step` and `MSV3_solar_arm_right.step`
- `MSV3_solar_panel_frame.step`
- matching `*_print.stl` files, already placed on the print bed
- `design_report.json` and `validation_report.json`

The STEP files open directly in Fusion 360 as editable solid bodies.

## Four-screw M2 closure for the revised user assembly

The current screw-fastened case variant is generated from the revised
`MSV3_brain_enclosure_assembly.step` at the project root. It preserves the
revised base, lid, solar parts, PCB reference, and internal PCB-pressure
geometry while replacing the four external cantilever snap stations with four
low-profile M2 screw stations at the original side locations (Y = 102 and 130
mm on both sides). The insert bosses stop at the base/lid seam instead of
rising through the electronics cavity, so the lid lifts off normally and the
PCB removal path stays fully open.

Each screw station is a 6 mm nominal semicircular pad with tangent Bezier
transitions into the enclosure sidewall over an 11 mm span. This eliminates
the bolted-on cylindrical-ear appearance while keeping the preferred screw
placement. The lid portion is only 1.70 mm tall and uses a flush 90-degree
countersink. The source's diagonal exterior corners and roof/floor edge
chamfers are replaced with a 4.20 mm-radius rounded-rectangle exterior; the
functional internal PCB supports and matching rim are not altered.

The files are under `output/m2_blended_side_closure`:

- `MSV3_brain_enclosure_case_closed_M2_blended_side.step` - separate base and
  lid bodies in the closed position
- `MSV3_brain_enclosure_assembly_M2_blended_side.step` - all five mechanical
  bodies, without the PCB
- `MSV3_brain_enclosure_fit_check_M2_blended_side.step` - all five mechanical
  bodies plus the complete PCB reference (37 MiB, not in Git: rebuild it with the commands below)
- `MSV3_brain_enclosure_base_M2_blended_side_inserts.step` and
  `MSV3_brain_enclosure_lid_M2_blended_side_countersunk.step` - individual
  editable bodies
- five individually oriented `*_print.stl` files for the revised base, lid,
  left arm, right arm, and solar-panel frame; these import directly into Bambu
  Studio or OrcaSlicer without Fusion 360
- `MSV3_M2_blended_side_slicer_pack.zip` - the five print-ready STL files and
  the lab print guide in one download
- `PRINT_IN_BAMBU_OR_ORCA.md` - slicer settings, orientations, and hardware
- `MSV3_M2_blended_side_report.json` and
  `MSV3_M2_blended_side_validation.json`

Closure hardware and modeled dimensions:

- Four M2 x 5 mm 90-degree countersunk flat-head screws are preferred; M2 x
  6 mm also clears the blind screw-tip relief. Countersunk screw length includes
  the head.
- Four 2.90 mm diameter x 3.20 mm long M2 heat-set inserts
- 2.90 mm diameter x 3.20 mm deep base insert pockets
- 2.40 mm lid clearance holes
- 4.20 mm top diameter x 0.90 mm deep 90-degree countersinks
- 6.00 mm nominal outside diameter at each blended side pad
- 0.05 mm vertical gap between the base boss and lid cap

Install the inserts downward into the four base bosses from the open seam before
fitting the lid, then install the screws through the flush lid-side
countersinks. The nearest edge of every blended boss remains 2.00 mm outside
the PCB envelope. The boss extrema retain 0.25 mm clearance to the folding
arms. The solar-wire passages and matching arm channel are on the back-view
left/positive-X side opposite USB, and the base-owned solar-pivot insert
entries remain open. The lid's top perimeter and base's bottom perimeter have
a 1.75 mm chamfer for a cleaner
exterior edge without changing the flat mating seam.

The base STL is floor-down and the lid STL is exterior-roof-down. No supports
are expected. Enable elephant-foot compensation or lightly deburr the four
bed-facing countersinks after printing. Use four perimeters around the blended
bosses and do not overtighten the M2 screws.

Regenerate and validate this variant from the repository root. The generators need the packages from
[Regenerating and validating](#regenerating-and-validating) once:

```powershell
node MSV3\hardware\MSV3_Probe_PCB_Enclosure\design\add_m2_case_screws.mjs
node MSV3\hardware\MSV3_Probe_PCB_Enclosure\tools\validate_m2_screw_closure.mjs
```

## Native Fusion 360 generator

To rebuild the design with a parametric Fusion timeline:

1. Open **Utilities > Scripts and Add-Ins** in Fusion 360.
2. Add `fusion/MSV3_Brain_Enclosure` as a script location.
3. Run **MSV3_Brain_Enclosure**.
4. The script creates Base, Lid, Left Arm, Right Arm, and Solar Panel Frame
   components and exports a native F3D plus STEP copies to
   `output/fusion_exports`.

The constants and user parameters expose the important board, panel, clamp,
wire-hole, and pivot dimensions for later adjustment.

## Suggested first print

- Material: PETG, ASA, or ABS; PETG is the easiest first prototype
- Layer height: 0.20 mm
- Walls/perimeters: 4
- Top/bottom layers: 5
- Supports: none expected with the supplied STL orientations
- Print one complete set before committing to a batch

Check the actual solar panel with calipers before final production. The supplied
30.4 x 54.4 mm recess gives 0.20 mm clearance per side around a true 30 x 54 mm
panel, but panel laminations and printer calibration can vary.

## Environmental note

This geometry is designed to be adhesive-sealed, but it is not yet a certified
watertight housing. Use conformal coating, completely bond the probe exit and
case seam, pot the wire passages after soldering, and pressure/leak-test a final
printed assembly before outdoor deployment.

## Regenerating and validating

Install the local geometry dependencies if needed:

```powershell
npm.cmd install --prefix MSV3\hardware\MSV3_Probe_PCB_Enclosure\tools\node
```

Generate and validate from the repository root:

```powershell
node MSV3\hardware\MSV3_Probe_PCB_Enclosure\design\generate_enclosure.mjs
node MSV3\hardware\MSV3_Probe_PCB_Enclosure\tools\validate_enclosure.js
```

The current validation passes all STEP/STL import, print-bed, PCB clearance,
PCB clamp, and five-solid assembly checks. Inspection images are under
`renders`.
