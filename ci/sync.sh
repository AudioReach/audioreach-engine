#!/bin/bash
# SPDX-License-Identifier: BSD-3-Clause
#
# Copyright (c) Qualcomm Technologies, Inc. and/or its subsidiaries.
#
# Sourced on the runner by the build action of audioreach-workflows, in the
# workspace, before the build container starts.
#
# Lists the pull requests that the description names with
# "Depends-on: owner/repo#number" in ${GITHUB_WORKSPACE}/depends-on.txt, one
# per line, for ci/build.sh. A repository has to be listed in
# ci/dependencies.txt of the BASE branch, so that a pull request cannot
# allow-list a repository for itself. Without a Depends-on line this does
# nothing. See ci/DEPENDS_ON.md.

ar_depends_on_list() {
    local out="${GITHUB_WORKSPACE}/depends-on.txt" event="${GITHUB_EVENT_PATH:-}" self="${GITHUB_REPOSITORY:-}"
    local re='^[ \t]*[Dd]epends-[Oo]n:[ \t]*([A-Za-z0-9._-]+/[A-Za-z0-9._-]+)#([1-9][0-9]{0,8})[ \t]*$'
    local body line ref repo base_repo base_ref tmp allow dup
    local -a refs=() keep=()

    rm -f "${out}" # never take the file of an earlier run for this one

    # Cheap test first: pushes, manual runs and descriptions without it need nothing else.
    [ -f "${event}" ] && grep -qi 'depends-on' "${event}" || return 0
    if ! command -v jq > /dev/null; then
        echo "::error title=Depends-on::jq is needed on the runner to read the pull request description"
        return 1
    fi

    # The description without fenced code and HTML comments, so that examples are not taken for lines.
    body=$(jq -r '.pull_request.body // ""' "${event}" | tr -d '\r' |
        awk '/^[ \t]*(```|~~~)/ { fence = !fence; next } !fence' |
        sed -e ':a;N;$!ba' -e 's/<!--[^>]*-->//g') || return 1

    while IFS= read -r line; do
        [[ ${line} =~ ^[[:space:]]*[Dd]epends-[Oo]n: ]] || continue
        if [[ ${line} =~ ${re} ]] && [[ ${BASH_REMATCH[1]} != *..* ]]; then
            ref="${BASH_REMATCH[1]}#${BASH_REMATCH[2]}"
            refs+=("${ref,,}") # GitHub names are case-insensitive
        else
            line="${line:0:80}"
            echo "::warning title=Depends-on::ignoring a malformed line (expected 'Depends-on: owner/repo#number'): ${line//[^[:alnum:] ._\/#:-]/?}"
        fi
    done <<< "${body}"
    [ "${#refs[@]}" -gt 0 ] || return 0

    # The allowlist of the base branch, fetched anonymously; nothing is checked out.
    base_repo=$(jq -r '.pull_request.base.repo.full_name // ""' "${event}") || return 1
    base_ref=$(jq -r '.pull_request.base.ref // ""' "${event}") || return 1
    if ! [[ ${base_repo} =~ ^[A-Za-z0-9._-]+/[A-Za-z0-9._-]+$ && ${base_ref} =~ ^[A-Za-z0-9_][A-Za-z0-9._/-]*$ &&
        ${base_ref} != *..* ]]; then
        echo "::error title=Depends-on::cannot tell the base branch from the event"
        return 1
    fi
    tmp=$(mktemp -d) || return 1
    if ! { git -C "${tmp}" init -q &&
        GIT_TERMINAL_PROMPT=0 git -C "${tmp}" fetch -q --depth=1 "https://github.com/${base_repo}.git" "refs/heads/${base_ref}"; }; then
        rm -rf "${tmp}"
        echo "::error title=Depends-on::cannot read ci/dependencies.txt from ${base_repo}@${base_ref}"
        return 1
    fi
    allow=$({ git -C "${tmp}" show FETCH_HEAD:ci/dependencies.txt 2> /dev/null || true; } |
        sed -e 's/#.*//' -e 's/[[:space:]]//g' | tr '[:upper:]' '[:lower:]' | sed -e '/^$/d')
    rm -rf "${tmp}"
    if [ -z "${allow}" ]; then
        echo "::warning title=Depends-on::Depends-on ignored: ci/dependencies.txt is missing or empty on ${base_ref}"
        return 0
    fi

    for ref in "${refs[@]}"; do
        repo="${ref%#*}"
        if [ "${repo}" = "${self,,}" ]; then
            echo "::error title=Depends-on::${ref}: a pull request cannot depend on its own repository"
            return 1
        fi
        if ! grep -qxF -- "${repo}" <<< "${allow}"; then
            echo "::warning title=Depends-on::${ref} is not listed in ci/dependencies.txt on ${base_ref}, skipped"
            continue
        fi
        case " ${keep[*]:-} " in *" ${ref} "*) continue ;; esac # named twice
        keep+=("${ref}")
    done
    [ "${#keep[@]}" -gt 0 ] || return 0

    dup=$(printf '%s\n' "${keep[@]}" | cut -d'#' -f1 | sort | uniq -d)
    if [ -n "${dup}" ]; then
        echo "::error title=Depends-on::more than one pull request of ${dup}, name one per repository"
        return 1
    fi
    printf '%s\n' "${keep[@]}" > "${out}"
    echo "Depends-on: ${keep[*]}"
}

ar_depends_on_list || exit 1
unset -f ar_depends_on_list
