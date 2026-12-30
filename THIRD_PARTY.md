# Third-Party Software

Elf3D source is licensed under the root `LICENSE`. Vendored dependencies and
runtime assets retain their own licenses and notices.

| Component | Version or revision | License | Notice |
| --- | --- | --- | --- |
| GLM | 1.0.3 | Happy Bunny or MIT | `third_party/glm/copying.txt` |
| GLAD | 2.0.8 | MIT and generated-file notices | `third_party/glad/LICENSE.txt` |
| Dear ImGui | docking revision `b8287e786bd5003f5c9f6e41949a2bf9f66ed819` | MIT | `third_party/imgui/LICENSE.txt` |
| GLFW | 3.4 | zlib/libpng | `third_party/glfw/LICENSE.md` |
| cgltf | 1.15 | MIT | `third_party/cgltf/LICENSE` |
| MikkTSpace | commit `3e895b49d05ea07e4c2133156cfa94369e19e409` | zlib | `third_party/mikktspace/LICENSE.txt` |
| zlib | 1.3.1 | zlib | `third_party/zlib/LICENSE` |
| libpng | 1.6.58 | PNG Reference Library License 2.0 | `third_party/png/LICENSE` |
| IJG libjpeg | 10 | IJG license | `third_party/jpeg/README` |
| Droid Sans | Android Open Source Project revision `dba35c0` | Apache 2.0 | `src/viewer/assets/font/DroidSans-LICENSE-APACHE-2.0.txt` |
| Madame Walker Theatre README screenshot subject | IUPUI University Library | CC BY 4.0 | `docs/assets/readme/ATTRIBUTION.md` |

GLAD uses the C generator from version 2.0.8 with
`python -m glad --reproducible --api gl:core=4.1 --extensions GL_ARB_clip_control --out-path <staging> c`.
The checked-in output is the native build input.

The corresponding source and notices are included in the repository and in the
applicable binary distribution.
