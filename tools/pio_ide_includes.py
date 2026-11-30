"""Omit absent ESP32-S3 SDK directories from PlatformIO's IDE metadata."""
from pathlib import Path

Import("env")

if env.IsIntegrationDump():
    Import("projenv")

    sdk = Path(env.PioPlatform().get_package_dir("framework-arduinoespressif32-libs"))
    includes = sdk / "esp32s3" / "include"
    # pioarduino 55.03.30 lists both paths even when the SDK omits them.
    missing = {
        path for path in (
            includes / "esp_system/port/soc",
            includes / "espressif__esp_matter/connectedhomeip/connectedhomeip/src/platform/ESP32/bluedroid",
        ) if not path.is_dir()
    }
    projenv.Replace(CPPPATH=[
        path for path in projenv["CPPPATH"]
        if Path(projenv.subst(path)) not in missing
    ])
