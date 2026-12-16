# PTB Pump Driver enclosure

The enclosure measures **73.2 × 92.8 × 47 mm** across the shell and rear cover. The pump head and tube fittings sit outside the 2 mm front face. The 40 mm pump stack locates the component face of the PCB. The fabricated board is **1.6 mm thick**, leaving **3.4 mm from the solder side to the flat rear cover**. Dry-fit the cover over the screw heads, pump tabs and trimmed leads before tightening it.

## Print and assemble

Print the [shell STL](output/PTB_Pump_Driver_shell.stl) and [rear cover STL](output/PTB_Pump_Driver_cover.stl) in their supplied orientations. The shell's exterior pump-mounting face and the cover's exterior face sit flat on the bed. STEP files for editing are in [output](output/).

1. Insert the motor through the Ø31 mm opening. Use two **M3 × 10 mm** screws through the pump plate and shell into **38 mm M3 female-to-female hex standoffs**. The two screw centers are 48.5 mm apart. Check screw engagement on the actual hardware.
2. Feed the pump tabs into the board's routed slots and secure the board to the standoffs with **M3 × 6 mm** screws. Fit the shell before soldering the pump tabs. With the cover off, the solder side remains accessible.
3. Verify that the DC plug seats fully in J1. The round port has a Ø16 mm bore and a Ø17 mm beveled entry. The nominal Ø15 mm plug boot has 0.5 mm radial clearance. Close the rear with four **M2 × 6 mm flat-head screws**. The printed bosses have Ø1.65 mm pilots for direct threading.

## Fit basis

The 2026-12-16 Altium STEP and Gerber/drill exports agree on the 62 × 87 mm board outline, the antenna-side notch and the pump hole spacing. The STEP supplied the DC jack location and component envelopes. Its `M1` includes solid proxies for the open-board 40 mm standoffs. The interference check shortens those proxies to 38 mm to represent the enclosure stack. The PCB and component models are used as mechanical references.

This is a first-fit print. The motor plate, tab protrusion, DC plug grip and screw fit still need a physical check. The pump opening, DC port and unsealed cover seam make this an indoor enclosure.

## Regenerate

With CadQuery 2.8 installed, run this from the repository root. Passing the exported board STEP checks the model for interference before writing the CAD and print files.

```powershell
python DisplayCenter/hardware/PTB_Pump_Driver/enclosure/build_enclosure.py --board-step "$env:USERPROFILE/Downloads/PTB_Pump_Driver.step"
```
