# Building against a pull request of another repository (`Depends-on`)

A pull request that needs a change from another AudioReach repository names
it in its description, and the pre-merge build builds that pull request first
and then this one against it, without a `SRCREV` bump or a new SDK:

```
Depends-on: AudioReach/audioreach-pal#153
```

Several lines are built in the order written, so list a dependency before
whatever needs it. Without a line the build is unchanged.

## What happens

1. `ci/sync.sh` runs on the runner, reads the lines, checks them against
   `ci/dependencies.txt` and writes the accepted ones to `depends-on.txt`.
2. `ci/depends_on.sh`, sourced by the build scripts after the SDK environment
   is set up, fetches `refs/pull/<number>/head` of each one and runs its build
   script for the same target (`$BUILD_SCRIPT`) with its own options and an
   empty environment.
3. What it installed in `build/` is copied into the SDK of the job and into
   `build/` of this repository, so it is found when this repository is built
   and `ci/files_to_copy.sh` puts it into the image rootfs, without headers,
   `.pc`, `.la` and `.a` files.

## Allowlist

`ci/dependencies.txt` lists the repositories that may be named, one
`owner/repo` per line. It is read from the **base branch**, so a pull request
cannot allow-list a repository for itself and the pull request that adds the
file cannot use `Depends-on`. A missing or empty file turns the feature off.

| Description | Result |
| --- | --- |
| no line | nothing changes |
| malformed line, or repository not in the allowlist | warning, skipped |
| the same pull request twice | built once |
| two pull requests of one repository, or this repository | CI fails |
| no such pull request, or its build fails | CI fails |

Editing the description starts the build again, but only when `Depends-on` is
in the old or the new text.

## Limits

* Dependencies of a dependency are not followed: list them all, in order.
* Only public repositories; git access is anonymous.
* The dependency needs the same build script and options file as this
  repository for the target.
