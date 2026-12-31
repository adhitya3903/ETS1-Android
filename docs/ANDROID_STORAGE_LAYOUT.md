# Euro Haul Simulator — Android storage layout

The app uses the Android app-specific files directory. The exact root is provided by Android and differs between the Standard and KitKat application IDs.

```text
files/
├── Documents/
│   ├── save/          # save-slot directory (UI can list/delete entries)
│   ├── mod/           # reserved for future mod support
│   ├── music/         # reserved for user music
│   ├── screenshot/    # reserved for screenshots
│   └── config.cfg     # UI/config data as implemented by the current build
├── Metadata/
│   └── base.scs       # user-supplied game archive
└── Others/
    └── eurotrucks.log # runtime diagnostics
```

## Game archive

- Standard build: `Android/data/com.ets1.mobile.port/files/Metadata/base.scs`.
- KitKat build: `Android/data/com.ets1.mobile.port.kitkat/files/Metadata/base.scs`.
- The archive is opened locally; the APK does not bundle proprietary ETS1 data.
- Use only game data you are legally entitled to use. Do not upload `base.scs`, extracted assets, save files or user music to GitHub.

The reader indexes ZIP-compatible SCS archives and supports Stored and Deflate entries. Unsupported archive variants (including ZIP64/multi-disk layouts) may be rejected.

## Saves and profiles

The native profile-store library can create/list/select profiles and write/read its own versioned career-state format. That format is **not** a decoder for the original ETS1 `.sii` saves. The current UI can enumerate and delete save-slot directories, but the Load action does not yet restore an in-game career/world. Profile storage still needs to be connected to New Game, profile selection and the UI save/load flow.

## Other folders

- `Others/eurotrucks.log` contains runtime diagnostics and asset-loading messages.
- `Documents/mod`, `Documents/music`, and `Documents/screenshot` are directory foundations; their complete user-facing workflows are not implemented.
- Do not assume that creating a directory means its related feature is finished.

Android 11 and newer restrict access to many `Android/data` directories. Use an authorized file manager or USB transfer method supported by the device.
