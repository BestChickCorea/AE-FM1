#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Fetches fm1-base, the platform AE FM1 is built on, at the commit it was tested with, into base/.
set -e
cd "$(dirname "$0")/.."
[ -d base ] || git clone https://github.com/charlesvestal/fm1-base base
git -C base checkout -q 6701f09b64f5ae2ec0f1a79f69b8b72af5f19bd5
git -C base submodule update --init --recursive
# AE FM1's own addition to its copy: the chip's temperature sensor
git -C base apply --reverse --check ../tools/patches/chip-temp.patch 2>/dev/null || git -C base apply ../tools/patches/chip-temp.patch
