// This fixture places the verified racket in the current skinned hand frame.
async function socketAttachment(rig) {
    const glb = Uint8Array.from(atob("__ATTACHMENT_GLB__"), value => value.charCodeAt(0));
    const contract = __ATTACHMENT_CONTRACT__;
    const source = decode(glb);
    const root = rootOf(source.doc);
    check(root.extras.assetId === contract.assetId, "Held asset identity differs from its handoff");
    const socketNodes = root.children.map(index => source.doc.nodes[index])
        .filter(node => node.extras?.socketId === contract.socket.name);
    check(socketNodes.length === 1, "Held asset must export its named socket");
    const socket = rig.matrix(socketNodes[0]);
    function close(left, right) {
        return left.length === right.length && left.every((value, i) => Math.abs(value - right[i]) < 1e-6);
    }
    const expected = socket.map((_, index) => contract.socket.localMatrix[index % 4][Math.floor(index / 4)]);
    check(close(socket, expected), "Held socket differs from the accepted handoff");
    const joint = rig.jointTransforms[contract.joint];
    check(joint, "The rig does not contain the requested hand");
    // The hand frame adds a fixed roll around the handle axis to expose the string bed.
    const halfRoll = contract.handleRollDegrees * Math.PI / 360;
    const gripFrame = rig.matrix({rotation: [0, Math.sin(halfRoll), 0, Math.cos(halfRoll)]});
    const target = rig.multiply(joint, gripFrame);
    // The exported grip is a rigid socket. Invert its rotation by transposition and express its negative offset in that basis.
    const inverse = [socket[0], socket[4], socket[8], 0, socket[1], socket[5], socket[9], 0,
        socket[2], socket[6], socket[10], 0, 0, 0, 0, 1];
    for (let row = 0; row < 3; row++) {
        inverse[12 + row] = -[0, 1, 2].reduce((sum, axis) => sum + inverse[axis * 4 + row] * socket[12 + axis], 0);
    }
    const placement = rig.multiply(target, inverse);
    check(close(rig.multiply(placement, socket), target), "Grip orientation and location must follow the animated hand");
    const hash = await glbHash(glb);
    check(hash === contract.glbSha256, "Held GLB bytes differ from the accepted digest");
    const primitives = staticPrimitives(source, root, point => rig.transform(placement, point));
    return {primitives, report: {slot: contract.slot, joint: contract.joint, glbSha256: hash,
        placement, gripFrame, gripWorld: rig.multiply(placement, socket), triangles: primitives.reduce(
            (sum, primitive) => sum + primitive.positions.length / 3, 0)}};
}
