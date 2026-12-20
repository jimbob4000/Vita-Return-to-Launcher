# Theme designer

The page is `docs/designer` (served by GitHub Pages from `docs/`); it needs no server or build tools to run. Try it locally with `python3 -m http.server --directory docs` and open http://localhost:8000/designer/.

`engine.c` is the plugin's own theme reader and drawing code (`plugin/theme.c`, `plugin/menu_draw.c`, `hide-livearea/menu_layers.h`) as WebAssembly. `build.py` compiles it and writes `docs/designer/data.js` with it, the menu's texts in the 20 languages and the example themes. Run it after changing any of those (needs clang with wasm32 and wasm-ld: `brew install lld` on macOS); `build.py --check` says whether data.js is up to date.
