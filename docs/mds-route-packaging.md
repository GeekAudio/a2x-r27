# Packaging the existing mds A2X route

The source patches are the deliverable. Supply the author's original r27
51e82230 devkit locally, build v15 with `tools/build.py`, and run the documented
regressions. Do not upload the devkit or generated executables.

`tools/package-mds-route.py` makes an **offline** fat route using the author's
existing `mkroute.sh`. It does not install a file, modify launchd or restart a
service. It accepts the measured three-slice mds route, checks its expected
input hash, and verifies both Apple ARM slices, host sections, entitlements,
existing designated requirement and signatures. It rejects changed inputs.

Example, from the repository root, using a native Python:

```sh
python3 tools/package-mds-route.py \
  --devkit /path/to/liberator-devkit \
  --host /path/to/verified-build/a2xhost-mac \
  --existing-route /System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks/Metadata.framework/Versions/A/Support/mds \
  --expected-route-sha256 SHA256_OF_THE_EXISTING_A2X_ROUTE \
  --output /path/to/new-workspace-package-directory
```

Review `audit.json` alongside the source/build/regression evidence. This helper
is specific to the measured mds packaging shape; it must not be applied as a
general installer for arbitrary system files. Repackaging the deployed v15
route with its tested host reproduced the identical whole-file SHA-256.

On the owner's machine, the separately authorized deployment atomically
updated the **already existing A2X x86_64 slice** and retained a hash-verified
rollback copy. Both Apple ARM slices, owner/group, mode, `restricted` flag and
the existing entitlement dictionary were preserved. Finder and the system
launch plist were not changed. A persistent route is loaded by the existing
service Program on later starts; a one-launch diagnostic override is not a
persistent deployment mechanism.

Do not remove protection flags, change security settings, overwrite an Apple
slice, or reset the index to make installation or validation pass. This repo
contains no root installer. A maintainer must integrate deployment within
their explicitly authorized A2X route-management scope, retaining a verified
rollback and checking the actual loaded process after service restart. An OS
update may replace a route; the current test does not promise survival across
OS upgrades or establish a completed whole-machine reboot acceptance.
