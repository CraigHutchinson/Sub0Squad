{{#deepEqual}}
Hint: assert.notDeepEqual/notDeepStrictEqual compares values, not references; use assert.notStrictEqual(a, b) to test distinct object/array instances.
{{/deepEqual}}
{{#floats}}
Hint: Float32Array stores 32-bit floats (~7 decimal digits); compare matrix/vector elements with epsilon tolerance (e.g. Math.abs(actual - expected) < 1e-5), never strict Float64 equality.
{{/floats}}
