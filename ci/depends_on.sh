#!/bin/bash
# SPDX-License-Identifier: BSD-3-Clause
#
# Copyright (c) Qualcomm Technologies, Inc. and/or its subsidiaries.
#
# Sourced by the build scripts once the SDK environment is set up. Builds the
# pull requests that ci/sync.sh listed in depends-on.txt, with the same build
# script as this job, and installs them into the SDK, so that this repository is
# built against them, and into build/, so that they reach the image with it.
# Without a Depends-on line this does nothing. See ci/DEPENDS_ON.md.

ar_depends_on_build() {
    local list="${GITHUB_WORKSPACE}/depends-on.txt"
    local script="${BUILD_SCRIPT:-ci/build.sh}" opts ref repo pr dep args dst

    [ -s "${list}" ] || return 0
    mkdir -p "${GITHUB_WORKSPACE}/build"

    # The per-target scripts of a repository read ci/rpi_build_options.txt for the Raspberry Pi
    # and ci/build_options.txt otherwise, the same as the workflow does for this job.
    opts=ci/build_options.txt
    [ "${script##*/}" = rpi_build.sh ] && opts=ci/rpi_build_options.txt

    while read -r -u 3 ref; do
        repo="${ref%#*}"
        pr="${ref#*#}"
        dep="${GITHUB_WORKSPACE}/depends-on/${repo//\//-}-${pr}"
        rm -rf "${dep}"
        git init -q "${dep}"
        GIT_TERMINAL_PROMPT=0 git -C "${dep}" fetch -q --depth=1 "https://github.com/${repo}.git" "refs/pull/${pr}/head" ||
            { echo "::error title=Depends-on::cannot fetch ${ref}"; exit 1; }
        git -C "${dep}" checkout -q FETCH_HEAD
        echo "Depends-on: ${ref} at $(git -C "${dep}" rev-parse HEAD)"
        [ -f "${dep}/${script}" ] && [ -f "${dep}/${opts}" ] ||
            { echo "::error title=Depends-on::${ref} has no ${script} or ${opts}"; exit 1; }

        # Its build starts from a clean environment with its own options, and finds the SDK installed here.
        args="$(sed -E 's/#.*$//' "${dep}/${opts}" | sed '/^[[:space:]]*$/d' | tr '\n' ' ')"
        ln -s "${GITHUB_WORKSPACE}/install" "${dep}/install"
        env -i PATH="${PATH}" HOME="${HOME:-/}" GITHUB_WORKSPACE="${dep}" BUILD_SCRIPT="${script}" \
            BUILD_ARGS="${args}" bash "${dep}/${script}" < /dev/null ||
            { echo "::error title=Depends-on::building ${ref} failed"; exit 1; }

        for dst in "${SDKTARGETSYSROOT}" "${GITHUB_WORKSPACE}/build"; do
            tar -C "${dep}/build" -cf - . | tar -C "${dst}" --keep-directory-symlink --no-overwrite-dir -xf -
        done
    done 3< "${list}"
    rm -rf "${GITHUB_WORKSPACE}/depends-on"
}

ar_depends_on_build
unset -f ar_depends_on_build
