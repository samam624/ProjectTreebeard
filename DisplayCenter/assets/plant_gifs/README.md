# Plant GIF Source Art

Put source animated plant GIFs in this folder.

Use simple lowercase filenames because the filename becomes the JSON art key:

```text
fern.gif        -> "art": "fern"
monstera.gif    -> "art": "monstera"
snake_plant.gif -> "art": "snake_plant"
```

Then regenerate firmware/web assets from the repo root:

```powershell
python scripts\generate_plant_sprites.py
```

## Planter color sheets

The planter color sprite sheets in `assets/` can be converted into animated
source GIFs:

```powershell
python scripts\generate_planter_sheet_gifs.py
```

This writes one GIF per plant into this folder. By default each generated GIF
keeps three deterministic random color frames from the source sheets so the ESP32
firmware stays small. Regenerate the embedded assets afterward:

```powershell
python scripts\generate_plant_sprites.py
```

Generated outputs are written to:

- `arduino/Treebeard_ESP32_Display_Runtime/plant_sprites.h`
- `arduino/Treebeard_ESP32_Display_Runtime/PlantSpriteCatalog.h`
- `ui/phone_page/scripts/plant_art.js`, the phone page's picture list
- `generated/plant_sprites/previews/`
