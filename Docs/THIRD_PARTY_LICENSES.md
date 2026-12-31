# Third-Party Licenses

This document lists the source and license information for third-party libraries and resource data included with ZNEngine.

> **Scope.** The BSD 3-Clause license in [LICENSE](../LICENSE) covers **ZNEngine-authored source
> code and the first-party assets explicitly identified below**. It does not cover third-party
> libraries or assets; each keeps its own license or usage terms. The following entries carry
> conditions worth calling out before reuse:
>
> - **`DamagedHelmet.glb` is non-commercial (CC BY-NC 4.0).** It is not licensed for commercial use
>   under its current terms — see the note in its section.
> - **`stanford-bunny.fbx` requires Stanford's permission for commercial use.** Free redistribution
>   and research use are permitted with source acknowledgement, but commercial use and inclusion
>   in a product for sale require permission — see the note in its section.
> - **`night_free_Bg.jpg` requires attribution (CC BY 3.0, not CC0).** Credit HDRI Hub anywhere the
>   demo is published, including the video description or end credits.
> - **`duplex.json` / `duplex.meshes` and `clinic.json` / `clinic.meshes` require attribution (CC BY 4.0).**
>   Credit buildingSMART International.

## Damaged Helmet

- File: `Resources/Models/DamagedHelmet.glb`
- Source: [KhronosGroup glTF Sample Assets](https://github.com/KhronosGroup/glTF-Sample-Assets/tree/main/Models/DamagedHelmet)
- Original model: Copyright 2016 theblueturtle_, licensed under the [Creative Commons Attribution-NonCommercial 4.0 International License](https://creativecommons.org/licenses/by-nc/4.0/)
- glTF rebuild and conversion: Copyright 2018 ctxwing, licensed under the [Creative Commons Attribution 4.0 International License](https://creativecommons.org/licenses/by/4.0/)

The model was rebuilt and converted to conform to the final glTF 2.0 specification. See the [upstream legal information](https://github.com/KhronosGroup/glTF-Sample-Assets/blob/main/Models/DamagedHelmet/README.md#legal) for details.

> **Non-commercial asset.** The two copyrights above are cumulative, not a choice: ctxwing's glTF
> rebuild is CC BY 4.0, but it is a derivative of theblueturtle_'s CC BY-NC 4.0 original, so the
> **NonCommercial condition carries through to this file**. `DamagedHelmet.glb` is used here only as
> a portfolio/demo asset in `MirrorBallScene` and is **not** covered by ZNEngine's BSD 3-Clause
> source license. Remove or replace it before any commercial use of this repository.

## Low Poly: Isometric Room

- File: `Resources/Models/room.glb`
- Original model: Low Poly: Isometric Room
- Creator: Mehmet Nizam Saltan (`@nizamsaltan`)
- Source: [Sketchfab](https://skfb.ly/oy78F)
- Original model license: [Creative Commons Attribution 4.0 International](https://creativecommons.org/licenses/by/4.0/)
- Original textures: Included with the original model and licensed under CC BY 4.0 by Mehmet Nizam Saltan.
- Modifications: Converted to glTF binary format and partially retextured for use in ZNEngine.
- Additional texture photographs: Copyright 2026 Jung Jiwon.

## Kenney Car Kit

- Files: `Resources/Models/sedan-sports.glb`, `Resources/Models/Textures/colormap.png`
- Creator: Kenney
- Source: [Kenney Car Kit](https://kenney.nl/assets/car-kit)
- License: [Creative Commons CC0 1.0 Universal](https://creativecommons.org/publicdomain/zero/1.0/)
- Usage: Vehicle models and textures used by `VehicleScene`.

## Duplex Apartment

- Files: `Resources/Worlds/duplex.json`, `Resources/Worlds/duplex.meshes`
- Credit: BSI (2020) "Duplex Apartment Test Files," buildingSMART International
- Source: [buildingSMART Community Sample Test Files](https://github.com/buildingsmart-community/Community-Sample-Test-Files), folder `IFC 2.3.0.1 (IFC 2x3)/Duplex Apartment`
- License: [Creative Commons Attribution 4.0 International License](https://creativecommons.org/licenses/by/4.0/)

Changed for ZNEngine by `Tools/import_building.py`: the architecture, plumbing and electrical files were
converted from IFC to the engine's world format and joined, straight pipes became cylinders, detailed
taps were simplified, window frames and the direction of some faces were repaired, colors were replaced,
and machines that are in two files were kept once. The original files are not included.

## Medical-Dental Clinic

- Files: `Resources/Worlds/clinic.json`, `Resources/Worlds/clinic.meshes`
- Credit: BSI (2020) "Medical-Dental Test Files," buildingSMART International
- Source: [buildingSMART Community Sample Test Files](https://github.com/buildingsmart-community/Community-Sample-Test-Files), folder `IFC 2.3.0.1 (IFC 2x3)/Medical-Dental Clinic`
- License: [Creative Commons Attribution 4.0 International License](https://creativecommons.org/licenses/by/4.0/)

Changed for ZNEngine by `Tools/import_building.py`: as the Duplex Apartment above. Pipes that were broken
or not joined in the drawings were joined, wires were laid, and floors were made from the outlines of the
rooms, as the files used here have none. The original files are not included.

## HDRI Night

- File: `Resources/Textures/night_free_Bg.jpg`
- Creator: HDRI Hub
- Source: [HDRI Night (free)](https://www.hdri-hub.com/hdrishop/freesamples/freehdri/item/74-hdr-night)
- License: [Creative Commons Attribution 3.0 Unported](https://creativecommons.org/licenses/by/3.0/) — **attribution required** (this is CC BY, not CC0)
- Usage: Night environment and skybox texture used by `MirrorBallScene`.
- Attribution: Carry the credit "HDRI Night © HDRI Hub, CC BY 3.0" wherever `MirrorBallScene` is
  shown, including a demo video's description or end credits — not only in this document.
- Modifications: The source HDRI was converted to JPEG for runtime loading (see the HDR note below).

## Stanford Bunny

- File: `Resources/Models/stanford-bunny.fbx`
- Source: [Stanford 3D Scanning Repository](https://graphics.stanford.edu/data/3Dscanrep/#bunny)
- Creator: Stanford University Computer Graphics Laboratory
- Reconstruction: Greg Turk and Marc Levoy
- Usage terms: The repository permits research use and free redistribution with source acknowledgement. Commercial use requires permission from Stanford under the repository's stated terms.
- Modifications: Converted to FBX format for use in ZNEngine.

> **Commercial-use restriction.** Stanford welcomes research use and free redistribution with
> acknowledgement, but the model and images made from it may not be used commercially or included
> in a product for sale without permission. `stanford-bunny.fbx` is therefore not covered by
> ZNEngine's BSD 3-Clause source license and must be removed, replaced, or separately cleared for
> commercial distribution.

## Qwantani Noon HDRI

- File: `Resources/Textures/qwantani_noon.jpg`
- Creators: Greg Zaal (photography), Jarod Guest (processing)
- Source: [Poly Haven](https://polyhaven.com/a/qwantani_noon)
- License: [Creative Commons CC0 1.0 Universal](https://creativecommons.org/publicdomain/zero/1.0/)
- Usage: Daytime environment texture used by `TestGameScene`.
- Modifications: Converted from the source HDRI to JPEG for runtime loading (see the note below).

## Earth at Night and Milky Way

- Files: `Resources/Textures/earth_night.jpg`, `Resources/Textures/earth_clouds.jpg`, `Resources/Textures/milky_way.jpg`
- Creator: Solar System Scope (INOVE)
- Source: [Solar Textures](https://www.solarsystemscope.com/textures/)
- License: [Creative Commons Attribution 4.0 International](https://creativecommons.org/licenses/by/4.0/) — **attribution required**
- Usage: Night lights, clouds and stars in `EarthScene`, which shows the credit on the screen.
- Modifications: Metadata removed. The clouds are made smaller (8192 to 4096 pixels across); the other two pictures are unchanged.

## Ground Pictures of the Earth (not in this repository)

- `EarthScene` fetches them while running and keeps them in `Resources/Downloads/` (gitignored, not in the package).
- Source: EOxCloudless https://cloudless.eox.at by EOX IT Services GmbH (Contains modified Copernicus Sentinel data 2025)
- License: [Creative Commons Attribution-NonCommercial-ShareAlike 4.0](https://creativecommons.org/licenses/by-nc-sa/4.0/) —
  **non-commercial only**, and pictures or videos of the scene need the credit too.
- Close to the ground, photos from planes for three countries, also with the credit on the screen while they are seen:
  - Japan: [GSI Tiles](https://maps.gsi.go.jp/development/ichiran.html) (seamlessphoto), Geospatial Information Authority of Japan,
    [terms](https://www.gsi.go.jp/kikakuchousei/kikakuchousei40182.html). Shown with other light and colors.
  - Switzerland: SWISSIMAGE, © swisstopo, [terms](https://www.swisstopo.admin.ch/en/terms-of-use-free-geodata-and-geoservices).
  - United States: Imagery from [The National Map](https://basemap.nationalmap.gov/arcgis/rest/services/USGSImageryOnly/MapServer),
    U.S. Geological Survey and USDA, in the [public domain](https://www.usgs.gov/faqs/what-are-terms-uselicensing-map-services-and-data-national-map). Alaska is left out.

## Heights of the Earth (not in this repository)

- `EarthScene` fetches them while running and keeps them in `Resources/Downloads/` (gitignored, not in the package).
- `Resources/Globe/ground.json`, a map of land and sea in squares of 2.8 degrees, is made from them and is in the repository.
- Source: Mapzen Terrain Tiles, [Terrain Tiles on AWS](https://registry.opendata.aws/terrain-tiles/), with the
  [attribution](https://github.com/tilezen/joerd/blob/master/docs/attribution.md) they ask for:
  - ArcticDEM terrain data DEM(s) were created from DigitalGlobe, Inc., imagery and funded under National Science Foundation awards 1043681, 1559691, and 1542736
  - Australia terrain data © Commonwealth of Australia (Geoscience Australia) 2017
  - Austria terrain data © offene Daten Österreichs – Digitales Geländemodell (DGM) Österreich
  - Canada terrain data contains information licensed under the Open Government Licence – Canada
  - Europe terrain data produced using Copernicus data and information funded by the European Union - EU-DEM layers
  - Global ETOPO1 terrain data U.S. National Oceanic and Atmospheric Administration
  - Mexico terrain data source: INEGI, Continental relief, 2016
  - New Zealand terrain data Copyright 2011 Crown copyright (c) Land Information New Zealand and the New Zealand Government (All rights reserved)
  - Norway terrain data © Kartverket
  - United Kingdom terrain data © Environment Agency copyright and/or database right 2015. All rights reserved
  - United States 3DEP (formerly NED) and global GMTED2010 and SRTM terrain data courtesy of the U.S. Geological Survey

## First-Party Assets

The following assets were created by the ZNEngine author and are distributed under the same
[BSD 3-Clause License](../LICENSE) as the engine source.

- Files: `Resources/Textures/studio_grey.jpg`, `Resources/Textures/ball_stripes.png`,
  `Resources/Textures/led.png`, `Resources/Textures/sound_words.png`,
  `Resources/Models/MirrorBall/mirrorball_a.fbx`
- Creator / Copyright: Copyright 2026 Jung Jiwon
- Usage: `studio_grey.jpg` is the studio environment and skybox texture used by `VehicleScene`;
  `ball_stripes.png` is the ball texture used by `FallingBallScene`;
  `led.png` is the light of one LED in `PinballScene`;
  `sound_words.png` holds the sound words of `StyleDoorScene`, drawn by `Tools/make_sound_words.py` without a font;
  `mirrorball_a.fbx` is the mirror-ball model used by `MirrorBallScene`.

## Note on environment texture formats

The environment maps above originate as HDRIs, but they ship here as **JPEG**, and
`EquirectCubeTexture::Init` loads them through WIC into `R8G8B8A8_UNORM`. The engine's environment /
skybox / IBL input is therefore **8-bit LDR**, not floating-point HDR. ZNEngine's HDR pipeline is
real but starts downstream: `SceneColor` is `R16G16B16A16_FLOAT`, and lighting, bloom, and ACES
tone-mapping all run at that precision. Loading Radiance `.hdr` or `.exr` source files directly into
a float cube format is not implemented.

## Libraries

### Assimp 6.0.5

- Files: `Library/Include/assimp`, `Library/Lib`, `Library/Bin/x64/assimp-vc143-mt.dll`
- Project: [Open Asset Import Library](https://github.com/assimp/assimp)
- License: BSD 3-Clause

Copyright (c) 2006-2026, assimp team

All rights reserved.

Redistribution and use of this software in source and binary forms, with or without modification, are permitted provided that the following conditions are met:

1. Redistributions of source code must retain the above copyright notice, this list of conditions and the following disclaimer.
2. Redistributions in binary form must reproduce the above copyright notice, this list of conditions and the following disclaimer in the documentation and/or other materials provided with the distribution.
3. Neither the name of the assimp team, nor the names of its contributors may be used to endorse or promote products derived from this software without specific prior written permission of the assimp team.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

### Dear ImGui 1.92.9 WIP

- Files: `ZN/ZNFramework/ThirdParty/imgui`
- Project: [Dear ImGui](https://github.com/ocornut/imgui)
- License: MIT
- Copyright: Copyright (c) 2014-2026 Omar Cornut and Dear ImGui contributors

### JSON for Modern C++ 3.12.0

- File: `ZN/ZNFramework/ThirdParty/nlohmann/json.hpp`
- Project: [nlohmann/json](https://github.com/nlohmann/json)
- License: MIT
- Copyright: Copyright (c) 2013-2025 Niels Lohmann

### Jolt Physics 5.7.0

- Files: `ZN/ZNFramework/ThirdParty/Jolt` (unmodified)
- Project: [Jolt Physics](https://github.com/jrouwe/JoltPhysics)
- License: MIT
- Copyright: Copyright 2021 Jorrit Rouwe

### Microsoft DirectX Components

- Files:
  - `Library/Include/DirectXTex`, `Library/Lib/Debug/DirectXTex.lib`, `Library/Lib/Release/DirectXTex.lib`
  - `ZN/ZNFramework/ThirdParty/DirectX/DDSTextureLoader12.h`
  - `ZN/ZNFramework/ThirdParty/DirectX/DDSTextureLoader12.cpp`
  - `ZN/ZNFramework/ThirdParty/DirectX/d3dx12.h`
- Projects: [DirectXTex](https://github.com/microsoft/DirectXTex),
  [DirectX Headers](https://github.com/microsoft/DirectX-Headers)
- License: MIT
- Copyright: Copyright (c) Microsoft Corporation

The following MIT License terms apply to Dear ImGui, JSON for Modern C++, Jolt Physics, and the Microsoft DirectX
components listed above. The copyright notices for each project are retained in their respective
entries and source files.

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
