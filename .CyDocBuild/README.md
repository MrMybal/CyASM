# Editing the CyASM manual

The reader is [Documentation.html](../Documentation/Documentation.html). Copy the entire
`Documentation/` folder to use it offline. Neither Node.js nor Python is required for reading.

To regenerate it, use Node.js 22+ and a built checkout of
[CyDoc 0.2.0](https://github.com/MrMybal/CyDoc/tree/v0.2.0). The reader and Studio have
separate versions. In a separate checkout of that tag, `npm ci` followed by `npm run build`
prepares the generator. The build script checks the reader's package metadata and runs both
`build` and `check`. Both commands write the export.

From the CyASM root, with CyDoc next to it, run

```sh
node .CyDocBuild/build.mjs
```

An optional argument selects a different path to the built CyDoc checkout.
Keep the CyDoc MIT notice in `assets/notices`. Edit the English pages in `manual/en`, then
translate the changed text in `manual/fr`. Match each page's ID, parent, order and heading
anchors. Increase `revision` and update `sourceRevision` in the reviewed translation.
Keep the CyASM version in `cydoc.config.json` in sync with CMake and the Python package.

After generation, open `Documentation/Documentation.html` directly. Try the example,
follow a section link, switch languages and search for `setModel`. Commit the source pages
and the complete export together. Keep local previews and working files under `internal/`.
