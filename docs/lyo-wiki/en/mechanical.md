# Mechanical integration

Use the two top 20-series aluminum rails to mount a host bracket, camera mast, or expansion plate. Use the top-view drawing below to lay out your mounts.

## Chassis specifications

| Item | Specification |
| --- | --- |
| Approximate enclosure dimensions (L × W × H) | 207 × 197.6 × 86.5 mm |
| Top mounting rails | Two 20-series aluminum extrusions, 130 mm center to center |
| Weight without battery | Approximately 2.65 kg |
| Static payload | Up to 50 kg with the chassis stationary |
| Moving payload reference | 15 kg on level, hard ground. Capacity varies with slope, surface material and evenness. Soft carpet increases rolling resistance. |
| Straight-line speed (firmware setting) | Approximately 0.001–0.50 m/s |
| Ground clearance | 10.0–10.5 mm |
| Drive wheel diameter / track width | 69 mm / 159 mm |
| Drive motors | Stepper motors with 3.71:1 reduction |
| Top expansion interfaces | Two TTL, RS485, CAN 2+2, Type-C UART, and Type-C USB. See [interface details](hardware.md#top-interfaces). |

In continuous speed control, the lowest nonzero wheel speed the firmware can command is about 0.001 m/s. The web driving speed slider and the wheel speed setting for distance and angle commands start at 0.005 m/s.

## Mounting drawings

![Chassis top and front views showing rail spacing, connector opening, and ground clearance](assets/lyo-d42.webp)

[Download the PDF drawing](assets/lyo-d42.pdf) · [Download the DXF drawing](assets/lyo-d42.dxf) · [Download the 3D model and URDF](models.md)

The 197.6 mm callouts in the top view refer to the housing edges. Use the drawing dimensions to lay out mounting plates. Allow extra space for the battery, plugs, and cables when defining your assembly envelope, and check fit on the chassis.

## Mounting fasteners

Use M4 screws with boat nuts or T-nuts sized for M4 threads and 20-series rails. To build a frame on top of the chassis, attach additional 20-series extrusions with angle brackets.
