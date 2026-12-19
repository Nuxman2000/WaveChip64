# Building WaveChip64

You need Python 3 with Pillow and Akai's [MPC Plugin SDK](https://github.com/inmusic-software/mpc-plugin-builder-sdk) (made with version 1.2).

1. Put this repository into the SDK as `plugins/WaveChip64`.
2. Run these commands in the SDK folder, in this order:

```
python plugins/WaveChip64/art/make_pixel_art.py
python tools/build.py plugins/WaveChip64
python plugins/WaveChip64/art/patch_tui.py
python plugins/WaveChip64/art/browser_tile.py
python tools/build.py plugins/WaveChip64
```

The first command draws all graphics into `assets/`. The second build is needed because `patch_tui.py` adds the meters, the tracker and the instrument page to the skin that the first build made.

| Folder | What is in it |
|---|---|
| `src/` | The plugin: sound engine, tracker, instruments, drum kits, pattern files |
| `art/` | Python scripts that draw the skin |
| `Content/` | Patterns and the MIDI and SID converter that ship with the plugin |
| `presets/` | Folders and names of the presets |
| `ui.json` | Pages and controls |

Please keep `uid`, the parameter ids and their order as they are. Saved projects depend on them.
