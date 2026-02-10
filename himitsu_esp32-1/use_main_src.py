#!/usr/bin/env python3
"""
PlatformIO pre-script to ensure only ESP-IDF main sources are used
"""

Import("env")

# Remove src directory from build sources if it exists
import os

# Get project directory
project_dir = env["PROJECT_DIR"]
src_dir = os.path.join(project_dir, "src")

# If src directory exists but is empty or only contains placeholder, ignore it
if os.path.exists(src_dir):
    src_contents = os.listdir(src_dir)
    if not src_contents or (len(src_contents) == 1 and src_contents[0] in ['.gitkeep', 'placeholder.c']):
        # Remove the src directory from the build process
        env.Replace(SRC_FILTER=[])
        print("INFO: Ignoring empty src directory, using ESP-IDF main sources only")
