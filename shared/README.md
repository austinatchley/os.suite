# What the plugins share

| Folder | What it is |
|---|---|
| `ui` | The theme, knobs, keys, displays, meters, the metal plate with its sections and name, the A/B compare, and the saved window size |
| `audio` | The short fade when bypass is switched |
| `fonts` | Inter and JetBrains Mono (SIL Open Font License) |
| `panel` | Pictures of the knobs, keys and metal, made by `art` |
| `art` | The 3D models and the scripts that turn them into `panel` |

A change here shows up in every plugin, so CI builds and tests all of them. What only one plugin needs stays in that
plugin's folder.

A plugin adds this folder after JUCE and links `os_shared_ui`. On macOS, `os_sign_bundles` signs its finished
bundles and checks them.

To change how the parts look, edit `art/parts.html` or `art/finish.py`, then run this in `art`:

```bash
npm install && npm run render
```

It needs Python with numpy, scipy and pillow.
