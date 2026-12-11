# AutoGate source provenance and licensing

The immutable files in `upstream/` come from [hotbso/AutoGate](https://github.com/hotbso/AutoGate/tree/2ad63d432fa07012cfbb810bfab0fb30cf237433), commit `2ad63d432fa07012cfbb810bfab0fb30cf237433` (master checked 2026-12-11).

- `autogate.c`, `autogate.h`: Jonathan Harris, copyright 2006–2013, GNU LGPL v2.1 as stated in the original file headers and upstream README. The license text is in the repository's root `LICENSE`.
- `README.md`: retained provenance and upstream licensing statement.
- The production adaptation is `src/autogate/autogate.c` and `autogate.h`. Its header records the integration changes; the state machine, geometry constants and aircraft databases derive from this pinned source. Holger Teutsch's hotbso fork supplies the XP12 beacon debounce behavior.
- The unchanged C source is compiled only into the offline test oracle, never into openSAM alongside the adapted implementation. `sound.c` is not imported; the harness supplies its no-audio test interface.

The upstream README separately licenses the kit's models and textures under CC BY 3.0. No AutoGate kit models, textures or sounds have been imported. Existing commercial scenery models/textures retain their own vendor terms. The test fixtures contain animation dataref read sequences, without meshes, textures or object file contents. The runtime uses openSAM's existing alert sound and X-Plane sound API.
