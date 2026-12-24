# Web window page

A page to check web windows by hand: two physical windows, one on `#canvas` and one on `#canvas1`, drawn from their
CPU buffers. Both start grey; R, G, B and W give each window its own colour (the table is on the page), any other key
turns both grey, and every key is logged under the canvases. Keys held with Ctrl, Alt or Meta, and repeats, change
nothing and keep their browser shortcuts.

## Build

The page builds with the web test bundle (`-tests False` skips both), so it needs a local emsdk (`$EMSDK`, default
`~/emsdk`):

```sh
python3 build_web.py -mode Release
```

The module (`OxC3_wpage.js`, `OxC3_wpage.wasm`), `index.html` and `style.css` land in `build/Release/web/wasm64/page/`.

Without an emsdk, the Web wasm64 job uploads the same folder as the `web-window-page` artifact of its run.

## Run

The page loads its module with a fetch, so it needs a server rather than a `file://` URL:

```sh
python3 -m http.server 8000 --directory build/Release/web/wasm64/page
```

Then open http://localhost:8000/ in a browser with WebAssembly Memory64 (the module is wasm64), such as a current
Chrome, Edge or Firefox, click the page and press keys.
