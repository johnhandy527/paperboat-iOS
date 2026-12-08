# Custom Model Assets

PaperBoat uses its existing Paper Mario 64 model and Fast3D resource pipeline. Custom models are loaded as asset replacements from the same resource archives as textures and other game data; the game does not load arbitrary desktop 3D interchange files at runtime.

## Supported mod packages

Put a custom model mod in the game's `mods/` directory. The engine discovers enabled `.o2r` and `.zip` archives and unpacked folders. `.otr` archives are also recognized by the mod manager when MPQ support is present. Prefer `.o2r` or `.zip` for portable mods.

On iPadOS, the game data directory is the app's `Documents` directory, so the mod folder is:

```
Documents/
  mods/
    my-model-pack.o2r
```

The app's document-sharing settings expose its Documents directory in Files. Copy the archive or extracted mod folder into `mods/`, then open **Mods** in PaperBoat, enable the mod, and restart the game. The current loader reads mods at startup; changing the enabled list does not hot-reload model resources.

## Replacing an existing model

A replacement is an archive-level resource override:

1. Start from a legally obtained, supported Paper Mario 64 dump and the matching PaperBoat extraction recipes.
2. Identify the exact virtual resource path used by the model in the extracted game archive. Preserve that path and the resource type expected by the game.
3. Build the replacement as Paper Mario-compatible model/display-list, vertex, and texture resources. Preserve required hierarchy, animation, material, and texture references where the original model expects them.
4. Package the replacement resources into an `.o2r` archive (or a ZIP with the same internal resource paths).
5. Put the package in `Documents/mods/`, enable it in the Mods window, and restart.

PaperBoat mounts the original game archive first, then the HD archive, then enabled mods. Mod load order determines conflicts: the highest-priority enabled mod wins when multiple archives contain the same virtual resource path. Use the Mods window's ordering controls to move a model pack above other packs that replace the same resource.

## Source model formats

`.obj`, `.fbx`, `.gltf`, and `.glb` are not model formats the PaperBoat runtime can load directly. Convert or rebuild source meshes into the game's supported Fast3D/PM64 resource format before packaging them. The project README links to the retro OTR/O2R generator and Fast64 Blender tooling; PM64 support in Fast64 is still incomplete, so validate generated resources against the target game asset and keep the original resource path/layout intact.

## Scope and limitations

- This system replaces existing model resources; it does not add a new general-purpose 3D renderer or automatically retarget arbitrary skeletons/animations.
- A model replacement may need matching animation, texture, material, and display-list resources. Replacing only one mesh can leave missing references or incompatible rendering state.
- Mods are local client assets. They are not uploaded to the online room service and are not synchronized to another player's device. Both players need compatible local assets if they expect the same appearance.
- The runtime does not include copyrighted game assets. Supply your own supported game dump and only distribute custom assets you have the right to share.
