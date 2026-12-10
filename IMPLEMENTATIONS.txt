Cityscape Implementation
========================

Overview
--------
City Design is the application's main theme. CityLayout owns the seeded
procedural data model and CityRenderer owns rendering resources and GPU
geometry. The fixed Manhattan-style map is divided into:

  Northwest (negative X, negative Z): industrial buildings
  Northeast (positive X, negative Z): high-rise buildings
  Southwest (negative X, positive Z): park, pond, and trees (no generated buildings)
  Southeast (positive X, positive Z): houses

  The three built districts are laid out as 3-by-3 street blocks. Each block
  has six candidate parcels; five are selected for buildings, leaving an open
  lot in each block. The districts contain 45 buildings each (135 total), with
  larger footprints and clear setbacks from roads and sidewalks. The southwest
  remains a dedicated park rather than being filled with buildings. Roads and
  other stable props do not move when buildings are regenerated. Parcel
  selection, dimensions, building forms, and apartment texture combinations
  are deterministic for a given seed. Press R to increment the active seed and
  regenerate. Each district uses its own ZoneGenerator strategy; shared block
  placement logic is centralized, while a district profile supplies its type,
  position, and size ranges.

Rendering and assets
--------------------
- Generated factory and high-rise geometry is expanded into a shared GPU
  vertex buffer and drawn in texture groups. Stable props are transformed once
  into three material/road-axis groups. The five source house meshes are each
  uploaded once and rendered with per-instance transforms; houses outside the
  camera frustum are skipped. Face culling is explicitly disabled during city
  rendering.
- Roads and sidewalks are separated from the non-road ground plane. The road
  surface uses procedural asphalt grain and dashed center-line markings in the
  city shader, avoiding external road texture assets.
- High-rise lower, middle, and roof sections independently select from the five
  supplied textures in data/ApartmentTextures. If a texture cannot be read, a
  procedural window facade is used and the load error is printed. The lower
  and middle facade images are vertically flipped when loaded to correct their
  source orientation; roof textures retain their original orientation.
- Factories use varied procedural cuboid, tiered, and gabled shapes. The
  housing district uses the five supplied Blender models, converted to
  packed glTF binary files for runtime loading through Assimp. Hidden helper
  objects, shadow catchers, and the default Blender cube are excluded during
  conversion. Model geometry is fitted to the randomized parcel dimensions.
  Embedded base-color textures and material colors are imported and sampled per
  mesh.
  The city uses simplified lighting, so Blender normal, metallic, roughness,
  and ambient-occlusion maps are not reproduced.
- The southwest park includes a pond and fixed trees. Street lamps line the
  main avenues.

Lighting and camera
-------------------
- The sun direction moves east-west through a continuous day/night cycle,
  with daylight lasting twice as long as nighttime. Directional diffuse,
  hemisphere ambient, and soft specular illumination, sky color, and facade
  window glow change with the cycle. The sun uses a larger visible disc.
  Texture colors are linearized before lighting and the result is gamma
  encoded for display. Degenerate or missing vertex normals fall back to
  screen-space geometric normals. Real-time shadow maps are intentionally
  omitted to keep the lighting lightweight.
- The city uses a dedicated first-person camera. WASD movement resolves
  building AABB collisions independently on X and Z, allowing wall sliding.

Controls and seeds
------------------
  WASD              Walk
  Mouse             Look around
  Left Shift        Sprint
  I                 Toggle inverted mouse Y
  Hold F            Rise
  Hold G            Descend to ground level
  R                 Regenerate with seed + 1
  Escape            Exit

The camera cannot descend below its normal walking eye height.

Start with a repeatable layout:

  ./build/sample --seed 42

The active seed and exact building count are printed to the console at startup
and after each regeneration.

Build, test, and run
--------------------
Run from the repository root because shader and asset paths are relative:

  cmake -S . -B build
  cmake --build build -- -j2
  ctest --test-dir build --output-on-failure
  ./build/sample --seed 42

The checked-in `.glb` house files are generated from the matching `.blend`
sources with:

  blender -b --python data/3dHouseModels/export_house_models.py
