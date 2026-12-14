# Temporary archive

This directory holds material retained for traceability but excluded from the active OCC source/build tree.

Rules:
- Do not delete archived material during the folder reorganization.
- Move files here only after checking whether they are referenced by the active CMake/build configuration, tests, documentation links, or runtime paths.
- Keep categories separate: `build-artifacts/`, `legacy-c/`, `legacy-cpp/`, `legacy-docs/`, `legacy-tests/`, `legacy-stdlib/`, `legacy-dependencies/`, and `duplicate-docs/`.
- Archive duplicate documents only after byte-for-byte comparison; similar titles are not sufficient.
- Do not place or modify anything from the protected `NFS Docs/` directory here.
- Record original paths in category notes when moving files.

The existence of this directory does not mean that any file has already been moved.
