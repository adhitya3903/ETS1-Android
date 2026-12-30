# ETS1 Android user storage

The app creates this layout under Android's app-specific files directory:

```text
files/
├── Documents/
│   ├── save/
│   ├── mod/
│   ├── music/
│   ├── screenshot/
│   └── config.cfg
├── Metadata/
│   └── base.scs
└── Others/
    └── eurotrucks.log
```

- Put the owned ETS1 `base.scs` archive in `Metadata/base.scs`.
- User save slots will be handled in `Documents/save` in a later milestone.
- Custom music belongs in `Documents/music`. MP3 and OGG playback still needs an audio decoder/player integration; creating the folder does not mean playback is implemented yet.
- Runtime diagnostics are appended to `Others/eurotrucks.log`.
- The current graphics settings are stored as `Documents/config.cfg`.
- `controls.def` will be added when Android control mapping is implemented, rather than creating an empty misleading file now.

Do not upload `base.scs`, personal save data, or user music to the GitHub repository.
