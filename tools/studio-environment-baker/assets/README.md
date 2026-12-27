# Gothic Palace environment

`palace-radiance.pfm` is the canonical offline source. It holds a 768 × 384
linear RGB equirectangular panorama with its rows stored bottom first. The
built-in ImageGen tool generated the base image. The bake input expands bright
glass and candle pixels into HDR radiance, blends the wrap and poles, and
retains a neutral base fill. The baker calibrates the spherical RGB mean and
uses the shared 32-pixel diffuse cube, 128-pixel reflection cube and BRDF LUT
layout.

```powershell
tools/build.ps1 -Scope Tools -Project elf3d_studio_environment_baker -Configuration Release
out/tools/Release/elf3d_studio_environment_baker.exe --output src/renderer/assets/palace_environment_v3.ibl --panorama tools/studio-environment-baker/assets/palace-radiance.pfm
```

Use `--verify` with the same paths to check the embedded bytes from the
canonical HDR source.

## ImageGen prompt

> Create one 2:1 full spherical 360×180 equirectangular panorama environment texture (lat-long projection) for reflection lighting in a 3D renderer. Original, photoreal fantasy Gothic royal palace interior, a monumental octagonal vaulted hall at blue hour, seen from a fixed center point at standing height, continuous architecture goes fully around the observer. The left/right edges must tile seamlessly as the same quiet wall bay, the extreme top and bottom wrap to the ceiling and dark polished stone floor poles. The vertical middle is the true horizon, no borders. Rich luxurious architectural details, carved stone pointed arches, detailed round rose windows with luminous garnet, amber, sapphire and emerald stained-glass tracery, dramatically curved bronze and gold chandeliers with warm candle flames, slender clustered columns and soaring ribbed vaulting. Spread 5–8 recognizable light groupings around all azimuths, with individually distinct shapes including circles, arches, sweeping curves and clusters, readable even in small mirror reflections. Dark slate with some cool ambient and distinct warm candle pools, lots of tonal detail, no extreme black crush. Bright cores for emissive glass and flames. Plausible physically rendered lighting and clean architectural visualization quality. Seamless horizontal wrap; coherent equirectangular projection; maintain a true 2:1 panorama aspect ratio. No humans, no logos, no text, no watermark.

## Design Interior environment

`interior-radiance.pfm` is the canonical 768 × 384 linear RGB source for the
default PBR environment. The built-in ImageGen tool generated the base
panorama. The HDR preparation reduces chroma, expands the brighter parts of
the oculus and pendants into radiance, and blends the panorama wrap and both
poles. The same baker calibrates the spherical RGB mean and produces the
renderer-ready cubemaps.

```powershell
out/tools/Release/elf3d_studio_environment_baker.exe --output src/renderer/assets/interior_environment_v3.ibl --panorama tools/studio-environment-baker/assets/interior-radiance.pfm
```

Use `--verify` to check the embedded bytes from the same source.

### ImageGen prompt

> Create one 2:1 full spherical 360×180 equirectangular panorama environment texture (lat-long projection) for reflection lighting. Original photoreal editorial architectural interior, a world-class contemporary design atelier / refined hospitality and workplace lounge, viewed from a fixed center point at standing height, full continuous interior around the observer. Quiet atmosphere, nearly neutral color palette like a sophisticated lighting studio: pale warm ivory plaster, soft gray-taupe stone, light oak, brushed pewter, linen, subdued olive accents only. Rich spatial design and very beautiful restrained material composition with sweeping curved walls, sculptural round-edged furniture, a curved fluted stone reception desk, tapered timber fins, an open circular stair or curving balustrade, and planted alcoves. Natural softly overcast daylight falls through tall elliptical arched openings with sheer curtains. Use well-defined but soft light silhouettes: an elliptical oculus, curved cove lighting sweeping around curved ceilings, a few suspended glowing opal spheres of varying diameter and one softly illuminated oval woven pendant. Minimize all rectangular lights, square windows, fluorescent grids, straight LED strips and axis-aligned bright shapes. Broad soft alabaster daylight, midtones with subtle depth, balanced cool/warm whites and natural gentle contrast. Fine organic materials, expressive premium interior design, believable architectural photography rather than a futuristic set. Lighting restrained and neutral enough for color evaluation. No bright multicolor decorations, neon, dramatic saturation, people, text, logo or watermark. The two side edges wrap as the same quiet wall bay, poles are ceiling and ground, middle row is true horizon; coherent seamless spherical panorama and true 2:1 canvas.
