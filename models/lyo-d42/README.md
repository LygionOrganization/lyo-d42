# Lyo-D42 model and URDF assets

Creator: **Lygion** · License: **CC BY 4.0**. See ATTRIBUTION.md and LICENSE-CC-BY-4.0.txt.

- `meshes/lowpoly_lyo-d42.stl`: original binary STL, **millimetres**, unmodified.
- `meshes/lyo_d42_visual_m.stl`: transformed **metre** mesh, X forward / Y left / Z up.
- `meshes/lyo_d42_visual.dae`: the same metric geometry with approximate photo-based materials.
- `urdf/lyo_d42.urdf`: a single rigid visual model plus a conservative box collision approximation.
- `model.json`: source hash, measured mesh bounds, coordinate transform and limitations.

The source has 198 vertices and 392 triangles. Its overall bounds are approximately
197.6 × 197.6 × 86.5 mm. These are mesh extents, not independently measured hardware dimensions.
The source's front is interpreted as -Y from the supplied Front reference and front recess.
Source +Z is up. In millimetres the transformed coordinates are:

```
robot X = -source Y + 44.603244781
robot Y =  source X
robot Z =  source Z + 34.902667999
```

The origin is the source bounding-box XY centre projected to the lowest mesh Z.
It is **not** a verified wheel-axle centre, centre of mass or IMU position. No calibration
offset is fabricated. Converted meshes are already in metres: use URDF scale 1 1 1.
Only the original millimetre STL would need scale 0.001 0.001 0.001.

To use the ROS 2 description package, extract this directory as `src/lyo_d42_description`
inside a ROS 2 workspace and run `colcon build --packages-select lyo_d42_description`.
Source the workspace and load the supplied URDF into your normal robot-state-publisher / RViz workflow.
The mesh URI resolves through the installed package share directory.

This is a visual starter, not a physics-ready simulation: wheels are not separate joints,
mass/inertia and axle/IMU offsets are not supplied, and the outer-box collision is approximate.
URDF/XML and mesh integrity are checked locally; ROS runtime and physical alignment are unverified.
The existing chassis firmware geometry (69 mm wheel diameter / 159 mm track) is unchanged.

The firmware embeds a compact copy of this geometry without network dependencies.
Its established display-X reversal is a viewer convention only; downloadable assets remain
right-handed. No heading integration is introduced. Rebuild geometry with
`python tools/build_product_model.py`, then regenerate the page with `python tools/embed_web.py`.
Run the browser IMU check to regenerate `preview.png`, then use
`python tools/package_product_model.py --wiki <local-checkout>` to create the standalone
model download and synchronize its bilingual wiki pages. This does not rebuild firmware
or download-tool release archives and does not deploy the wiki.

References: [ROS coordinate conventions](https://www.ros.org/reps/rep-0103.html),
[URDF visual meshes](https://github.com/ros/urdf_tutorial/blob/ros2/urdf/05-visual.urdf).

The package maintainer email is an explicit example.invalid placeholder; replace it before publishing a ROS package.
