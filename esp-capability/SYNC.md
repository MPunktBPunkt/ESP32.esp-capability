# SYNC — esp-hub-base vendor policy

Consumer: **ESP32.esp-capability**  
Source: `MPunktBPunkt/ESP32.esp-hub` → `esp-hub-base` **1.12.0**  
Pinned revision: `82019757887ecc982de0af0debc51fc22c78f8c9`  
Checked on 2026-12-04: hub HEAD `f8c9f938191670fa11a64a755e2396c7d48cd0fe` still reports `FW_VERSION "1.12.0"`.  
Tool: `tools/hub_base_sync.py` → hub `hub_base_vendor_sync.py`  
Manifest: `hub-base.manifest.json`

## Commands

```bash
python3 esp-capability/tools/hub_base_sync.py check
python3 esp-capability/tools/hub_base_sync.py sync
python3 esp-capability/tools/pack_ui.py
```

## Rules

- **BASE_SYNC** — 1:1 from the pinned revision. Do not hand-edit. Sync restores.
- **INTENTIONAL_FORK** — none.
- **GENERATED** — `UiPagesGz.h` via `pack_ui.py`. Sync does not overwrite it.
- Capability engine code stays in `src/capability/` and does not include hub headers.
- The hub adapter stays in `src/adapter/`.
