Plan a modular 3D browser application using vendored offline ThreeJS (`vendor/three.module.min.js`).
A stub, as a scaffold FILE block, for every .js or .mjs file a developer item writes (exporting every name the tests import, with bodies that do nothing and never throw).
The page loads the modules; the harness builds the one-file copy. A page's contract names the id of every element a test touches, and tests select by id or aria-label, never by position.
