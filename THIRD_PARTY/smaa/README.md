# SMAA 1x (Subpixel Morphological Antialiasing)

This directory records the origin and license of the SMAA 1x post-process antialiasing integrated in
`runtime/vk_smaa.c`, `runtime/vk_smaa.h` and `runtime/shaders/smaa_edge.comp`, `smaa_weights.comp`,
`smaa_neighborhood.comp` (compiled to `runtime/smaa_edge_spv.h`, `smaa_weights_spv.h`,
`smaa_neighborhood_spv.h` by `tools/build_shaders.py`).

## Origin

- Project: iryoku/smaa (SMAA), https://github.com/iryoku/smaa
- Commit: `71c806a838bdd7d517df19192a20f0c61b3ca29d` (2013-11-06, "Fix a bug in the splitscreen mode.")
- Files taken from upstream at that commit:
  - `LICENSE.txt` (copied verbatim to this directory)
  - `SMAA.hlsl` (copied verbatim to this directory as the reference for the port)
  - `Textures/AreaTex.h` (160x560 R8G8_UNORM, `areaTexBytes`, 179200 bytes; SHA-256 of the upstream
    file `1933bf43ce86ba71f7ed5f0fa94b148610c634dc3395b9bc67a817d51ee73af2`, SHA-256 of its decoded
    bytes `35065cef2a02cabcad711d6bf430239ae64e27d71c4e4fa06f29cce2c992f0d2`)
  - `Textures/SearchTex.h` (64x16 R8_UNORM, `searchTexBytes`, 1024 bytes; SHA-256 of the upstream file
    `1fac315ab5f87b60083c9b8387af17f056204d3d1bf21500f2acc5b3e8c1a37a`, SHA-256 of its decoded bytes
    `3694eae5e9d44b8ebb4415a13f8c7b94dc08a2fc86658434d771c4610fe5744d`)

The upstream `Textures/AreaTex.h` file is larger than this repository's 1 MiB per-file limit, so its bytes (and
`SearchTex.h`'s) are not committed as separate headers: they are embedded as hex strings (`k_smaa_area_hex`,
`k_smaa_search_hex`) in `runtime/vk_smaa.c` and decoded into Vulkan images at the first SMAA frame. The bytes
are the decoded `areaTexBytes` and `searchTexBytes` arrays of the upstream headers above, unchanged.

## License

MIT. See `LICENSE.txt` in this directory (Copyright (C) 2013 Jorge Jimenez, Jose I. Echevarria, Belen Masia,
Fernando Navarro, Diego Gutierrez; the same notice heads `SMAA.hlsl` and the shader sources).

## Use in this repository

- `runtime/vk_smaa.c` ports `SMAA.hlsl` (HIGH preset, color edge detection: `SMAAColorEdgeDetectionPS`,
  `SMAABlendingWeightCalculationPS`, `SMAANeighborhoodBlendingPS`) into three Vulkan compute shaders and runs
  them inside the replay's command buffer on the tonemapped 3D picture before the upscaler and the UI/HUD.
- `runtime/shaders/smaa_edge.comp`: edge detection (first pass).
- `runtime/shaders/smaa_weights.comp`: blending weight calculation (second pass) with AreaTex and SearchTex.
- `runtime/shaders/smaa_neighborhood.comp`: neighborhood blending (third pass).
- The lookup tables are created as device-local Vulkan images in `runtime/vk_smaa.c`; no external files are
  needed at runtime.
