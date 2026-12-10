# Injects the firmware version and the PlatformIO environment into the build.
#
# The version is taken from the ESPINDMD_VERSION environment variable (set by
# the release workflow) and falls back to `git describe` for local builds.
# The environment name is used by the OTA update to pick the matching binary.
#
# Only applied to the project sources, so a new version does not trigger a
# rebuild of the framework and libraries.

import os
import sys

Import("env", "projenv")

sys.path.insert(0, os.path.join(env["PROJECT_DIR"], "scripts"))
from espindmd_version import get_version  # noqa: E402


version = get_version(env["PROJECT_DIR"])
print("esPINDMD version: " + version)
projenv.Append(
    CPPDEFINES=[
        ("ESPINDMD_VERSION", env.StringifyMacro(version)),
        ("ESPINDMD_ENV", env.StringifyMacro(env["PIOENV"])),
    ]
)
