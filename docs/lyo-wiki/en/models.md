# 3D Models and URDF Assets

Use the complete URDF package for a robot description, or download an individual mesh for a fit check. Verify units, wheel diameter, and track after importing.

![Lyo-D42 low-poly product model](assets/lyo-d42-model-preview.png)

Creator and attribution: **Lygion**. The model and derived assets use [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/): sharing, adaptation and commercial use are allowed with attribution, a license link and an indication of changes. The archive includes the full license and attribution notice.

Suggested credit: `Lyo-D42 low-poly model by Lygion, CC BY 4.0.`

| Download | Contents and units |
| --- | --- |
| [Complete model and URDF asset package](assets/Lyo-D42-model-assets-1.0.0.zip) | Original STL, metric STL, colored DAE, ROS 2 description package, preview, license and SHA256 |
| [Original STL](assets/lowpoly_lyo-d42.stl) | **Millimetres**, byte-for-byte original |
| [Converted STL](assets/lyo_d42_visual_m.stl) | **Metres**, X forward / Y left / Z up |
| [Colored COLLADA / DAE](assets/lyo_d42_visual.dae) | **Metres**, approximate silver shell, dark recesses and light lamp surface |
| [Download checksums](assets/model-manifest.json) | SHA256 and size for each download |
| [Full license text](assets/lyo-d42-model-license.txt) | CC BY 4.0 |

## Dimensions and frame

The low-poly mesh has 198 vertices and 392 triangles, with bounds of approximately **197.6 × 197.6 × 86.5 mm**. These are mesh dimensions, not independently measured hardware dimensions.

The source front is interpreted as -Y from the Front reference and front recess; +Z is up. Converted downloads use a right-handed frame: X forward, Y left, Z up. The origin is the bounding-box XY centre projected to the lowest mesh Z, **not a calibrated axle centre, centre of mass or IMU location**. See the bundled `model.json` for the transform and source hash.

Use `scale="1 1 1"` for the converted metre STL / DAE. Only the original millimetre STL needs `scale="0.001 0.001 0.001"`, with its source-frame mounting pose configured separately.

## URDF starter

Extract `lyo_d42_description` into a ROS 2 workspace's `src` directory, run `colcon build --packages-select lyo_d42_description`, source the workspace, and load `urdf/lyo_d42.urdf` through your existing robot-state-publisher / RViz workflow.

This supplies a single rigid visual and a conservative bounding-box collision shape. Wheels are not separate joints. Mass, inertia and axle/IMU mounting offsets are not supplied; add measured parameters before physics simulation. The maintainer email is an explicit placeholder to replace before ROS package publication. Mesh integrity, XML and resource paths are checked locally; **ROS runtime and physical alignment remain unverified**.

Firmware geometry, including 69 mm wheels and 159 mm track, is unchanged. The web viewer's established display-X reversal does not alter downloadable meshes. The embedded model works offline and follows gravity-based inclination without heading integration. Reference photos are not redistributed. Firmware and third-party software retain their separate licenses.
