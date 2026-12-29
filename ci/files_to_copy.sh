#!/bin/bash
# SPDX-License-Identifier: BSD-3-Clause
#
# Copyright (c) Qualcomm Technologies, Inc. and/or its subsidiaries.
#
# Sourced as root by the image job of audioreach-workflows, with the rootfs of
# the image mounted at /tmp/rootfs. Copies everything that the build installed
# in build/, which includes what the "Depends-on" dependencies installed, except
# the files that only a build needs: headers, pkg-config files, libtool archives
# and static libraries.

# build/ is next to ci/, wherever the job mounts the checkout
build_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)/build"

# A tar pipe, so that an existing symlink such as /lib -> usr/lib in the rootfs
# is kept when build/ has a lib directory, and the files belong to root. It is
# verbose, so that the log of the job lists what went into the image.
(
    set -o pipefail
    tar -C "${build_dir}" --exclude=./usr/include --exclude=pkgconfig \
        --exclude='*.la' --exclude='*.a' -cf - . |
        tar -C /tmp/rootfs --keep-directory-symlink --no-same-owner --no-overwrite-dir -xvf -
)
