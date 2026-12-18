// The proving profile evaluates joint transforms and linear blend skinning at clip endpoints.
// It uses the exact GLB buffers consumed by the WebGL2 preview.
function skinPrimitives(doc, read, posed) {
    const matrices = new Map();
    const animated = new Map();
    const clip = doc.animations?.[0];
    check(clip?.channels.length, "Skinned asset needs an animation clip");
    let durationSeconds = 0;
    for (const channel of clip.channels) {
        const {node, path} = channel.target;
        const width = {translation: 3, rotation: 4, scale: 3}[path];
        check(width, "Only joint TRS tracks are supported");
        const sampler = clip.samplers[channel.sampler];
        const times = read(sampler.input, 1).flat();
        const keys = read(sampler.output, width);
        check(times.length === keys.length && times.length >= 2 &&
            times.every((time, i) => !i || time > times[i - 1]), "Invalid clip keys");
        durationSeconds = Math.max(durationSeconds, times.at(-1) - times[0]);
        const state = animated.get(node) || {};
        state[path] = posed ? keys.at(-1) : keys[0];
        animated.set(node, state);
    }

    const identity = [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1];
    function multiply(a, b) {
        return Array.from({length: 16}, (_, index) => {
            const row = index % 4;
            const column = index - row;
            return [0, 1, 2, 3].reduce((sum, k) => sum + a[k * 4 + row] * b[column + k], 0);
        });
    }
    function matrix(node, pose = {}) {
        if (node.matrix) return node.matrix;
        const [x, y, z, w] = pose.rotation ?? node.rotation ?? [0, 0, 0, 1];
        const [sx, sy, sz] = pose.scale ?? node.scale ?? [1, 1, 1];
        const [px, py, pz] = pose.translation ?? node.translation ?? [0, 0, 0];
        return [
            sx*(1-2*(y*y+z*z)), sx*2*(x*y+z*w), sx*2*(x*z-y*w), 0,
            sy*2*(x*y-z*w), sy*(1-2*(x*x+z*z)), sy*2*(y*z+x*w), 0,
            sz*2*(x*z+y*w), sz*2*(y*z-x*w), sz*(1-2*(x*x+y*y)), 0,
            px, py, pz, 1,
        ];
    }
    function transform(matrix, [x, y, z]) {
        return [0, 1, 2].map(row => matrix[row] * x + matrix[4+row] * y + matrix[8+row] * z + matrix[12+row]);
    }
    function visit(index, parent) {
        check(!matrices.has(index), "Shared or cyclic rig node");
        const m = multiply(parent, matrix(doc.nodes[index], animated.get(index)));
        matrices.set(index, m);
        for (const child of doc.nodes[index].children || []) visit(child, m);
    }
    for (const root of doc.scenes[doc.scene || 0].nodes) visit(root, identity);

    const primitives = [];
    const footBottoms = [];
    const jointTransforms = new Map();
    for (const [index] of matrices) {
        const node = doc.nodes[index];
        if (node.mesh === undefined) continue;
        check(node.skin !== undefined, "Unbound character mesh");
        const skin = doc.skins[node.skin];
        const inverse = read(skin.inverseBindMatrices, 16);
        check(inverse.length === skin.joints.length, "Wrong number of inverse bind matrices");
        const joints = skin.joints.map((joint, i) => {
            check(matrices.has(joint), "Missing joint in scene");
            jointTransforms.set(doc.nodes[joint].name, matrices.get(joint));
            return multiply(matrices.get(joint), inverse[i]);
        });
        for (const primitive of doc.meshes[node.mesh].primitives) {
            const attrs = primitive.attributes;
            const positions = read(attrs.POSITION, 3);
            const indices = read(primitive.indices, 1).flat();
            const bones = read(attrs.JOINTS_0, 4);
            const weights = read(attrs.WEIGHTS_0, 4);
            check(positions.length === bones.length && bones.length === weights.length, "Skin accessor counts differ");
            const deformed = positions.map((position, vertex) => {
                const w = weights[vertex];
                check(w.every(weight => weight >= 0 && weight <= 1) &&
                      Math.abs(w.reduce((sum, weight) => sum + weight, 0) - 1) < 0.0001, "Skin weights must sum to one");
                return w.reduce((sum, weight, influence) => {
                    if (!weight) return sum;
                    const joint = joints[bones[vertex][influence]];
                    check(joint, "Skin references a missing joint");
                    return transform(joint, position).map((value, axis) => sum[axis] + value * weight);
                }, [0, 0, 0]);
            });
            const geometry = indices.map(i => deformed[i]);
            if (node.name.includes("foot") || node.name.includes("paw")) {
                footBottoms.push(geometry.reduce((bottom, point) => Math.min(bottom, point[1]), Infinity));
            }
            primitives.push({positions: geometry, uv: indices.flatMap(() => [0, 0]),
                material: doc.materials[primitive.material].pbrMetallicRoughness || {},
                materialName: doc.materials[primitive.material].name});
        }
    }
    check(footBottoms.length > 0 && jointTransforms.size >= 8, "Character lacks a foot contact or sufficient named joints");
    return {primitives, jointTransforms: Object.fromEntries(jointTransforms), multiply, matrix, transform,
        clip: {name: clip.name, durationSeconds}, footBottom: Math.min(...footBottoms)};
}
