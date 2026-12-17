// WebGL2 presentation. The game state and its keyboard controls have no rendering dependency.
const canvas = document.querySelector("canvas");
const gl = canvas.getContext("webgl2", {preserveDrawingBuffer: true, antialias: true});
const statusText = document.querySelector("#status");

function colour(hex) {
    return [1, 3, 5].map(offset => parseInt(hex.slice(offset, offset + 2), 16) / 255);
}

function shader(type, text) {
    const shader = gl.createShader(type);
    gl.shaderSource(shader, text);
    gl.compileShader(shader);
    check(gl.getShaderParameter(shader, gl.COMPILE_STATUS), gl.getShaderInfoLog(shader));
    return shader;
}

function programForCourt() {
    const program = gl.createProgram();
    gl.attachShader(program, shader(gl.VERTEX_SHADER, `#version 300 es
        layout(location=0) in vec3 rest;
        layout(location=1) in vec3 action;
        layout(location=2) in vec2 uv;
        uniform mat4 camera;
        uniform mat4 model;
        uniform float swing;
        out vec2 texCoord;
        out vec3 position;
        void main() {
            vec4 world = model * vec4(mix(rest, action, swing), 1.);
            gl_Position = camera * world;
            position = world.xyz;
            texCoord = uv;
        }`));
    gl.attachShader(program, shader(gl.FRAGMENT_SHADER, `#version 300 es
        precision highp float;
        uniform vec3 paint;
        uniform bool mapped;
        uniform sampler2D pattern;
        in vec3 position;
        in vec2 texCoord;
        out vec4 pixel;
        void main() {
            vec3 normal = normalize(cross(dFdx(position), dFdy(position)));
            float light = .74 + .24 * abs(dot(normal, normalize(vec3(-.35, .85, .32))));
            pixel = vec4(paint * light, 1.) * (mapped ? texture(pattern, texCoord) : vec4(1.));
        }`));
    gl.linkProgram(program);
    check(gl.getProgramParameter(program, gl.LINK_STATUS), gl.getProgramInfoLog(program));
    gl.useProgram(program);
    gl.enable(gl.DEPTH_TEST);
    return Object.fromEntries(["camera", "model", "swing", "paint", "mapped"].map(
        key => [key, gl.getUniformLocation(program, key)]));
}

function matrixProduct(a, b) {
    return Array.from({length: 16}, (_, i) => {
        const row = i % 4, col = i - row;
        return [0, 1, 2, 3].reduce((sum, k) => sum + a[4 * k + row] * b[col + k], 0);
    });
}

function at(x, y, z, yaw = 0) {
    const c = Math.cos(yaw), s = Math.sin(yaw);
    return [c, 0, -s, 0, 0, 1, 0, 0, s, 0, c, 0, x, y, z, 1];
}

function viewProjection() {
    const eye = [7.8, 11.3, 23.8], target = [0, 0, -2.0];
    const norm = v => { const length = Math.hypot(...v); return v.map(x => x / length); };
    const cross = ([ax, ay, az], [bx, by, bz]) => [ay*bz-az*by, az*bx-ax*bz, ax*by-ay*bx];
    const z = norm(eye.map((v, i) => v - target[i]));
    const x = norm(cross([0, 1, 0], z));
    const y = cross(z, x);
    const offset = axis => -axis.reduce((sum, v, i) => sum + v * eye[i], 0);
    const view = [x[0], y[0], z[0], 0, x[1], y[1], z[1], 0, x[2], y[2], z[2], 0, offset(x), offset(y), offset(z), 1];
    const f = 1 / Math.tan(43 * Math.PI / 360);
    const near = .2, far = 100;
    const projection = [f * canvas.height / canvas.width, 0, 0, 0, 0, f, 0, 0,
        0, 0, (far + near) / (near - far), -1, 0, 0, 2 * far * near / (near - far), 0];
    return matrixProduct(projection, view);
}

function boxPoints(x, y, z, width, height, length) {
    const points = [
        [x, y, z], [x + width, y, z], [x + width, y + height, z], [x, y + height, z],
        [x, y, z + length], [x + width, y, z + length],
        [x + width, y + height, z + length], [x, y + height, z + length]
    ];
    const faces = [[0, 3, 2, 1], [4, 5, 6, 7], [0, 1, 5, 4], [3, 7, 6, 2], [0, 4, 7, 3], [1, 2, 6, 5]];
    return faces.flatMap(([a,b,c,d]) => [a,b,c,a,c,d].map(i => points[i]));
}

function stadium() {
    const groups = new Map();
    const add = (paint, ...dimensions) => {
        const group = groups.get(paint) || [];
        group.push(...boxPoints(...dimensions));
        groups.set(paint, group);
    };
    const palette = inputs.court;
    add("#36535a", -12.8, -.38, -20.2, 25.6, .27, 36.1);
    add(palette.surround, -8.4, -.1, -15.7, 16.8, .09, 31.4);
    add(palette.court, -4.115, -.017, -11.885, 8.23, .016, 23.77);
    for (const x of [-4.115, 4.115])
        add(palette.lines, x - .024, -.001, -11.91, .048, .004, 23.82);
    for (const z of [-11.885, -6.4, 6.4, 11.885])
        add(palette.lines, -4.115, -.001, z - .025, 8.23, .004, .05);
    add(palette.lines, -.024, -.001, -6.4, .048, .004, 12.8);
    add("#e5e9df", -4.51, .904, -.025, 9.02, .047, .05);
    for (const x of [-4.53, 4.46]) add("#334853", x, 0, -.045, .09, 1.06, .09);
    for (let row = 1; row < 8; row++) add("#637879", -4.47, row * .111, -.011, 8.94, .014, .017);
    for (let column = -22; column <= 22; column++)
        add("#637879", column * .198, .07, -.011, .011, .836, .017);
    add("#84918a", -8.4, 0, -16.05, 16.8, .33, .35);
    for (let row = 0; row < 5; row++) {
        const y = row * .31, step = row * .64;
        for (const x of [-8.55 - step, 7.9 + step]) {
            add("#556973", x, 0, -15.6, .66, y + .23, 24.7);
            add(row % 2 ? "#327383" : "#468a97", x, y + .23, -15.6, .66, .11, 24.7);
        }
        add("#627582", -8.55, 0, -16.05 - step, 17.1, y + .29, .65);
        add(row % 2 ? "#327383" : "#468a97", -8.55, y + .29, -16.05 - step, 17.1, .12, .65);
    }
    for (const x of [-9.3, 9.3]) {
        add("#73868a", x, 0, -13.2, .13, 6.4, .13);
        add("#eceddb", x - .37, 6.31, -13.35, .87, .17, .48);
    }
    return [...groups].map(([paint, positions]) => ({positions, colour: colour(paint)}));
}

function ballGeometry() {
    const positions = [];
    const point = (lat, lon) => {
        const y = Math.cos(lat), r = Math.sin(lat);
        return [r * Math.cos(lon) * .083, y * .083, r * Math.sin(lon) * .083];
    };
    for (let row = 0; row < 8; row++) for (let col = 0; col < 12; col++) {
        const lo = row * Math.PI / 8, hi = (row + 1) * Math.PI / 8;
        const left = col * Math.PI / 6, right = (col + 1) * Math.PI / 6;
        const a = point(lo, left), b = point(hi, left), c = point(hi, right), d = point(lo, right);
        positions.push(a, b, c, a, c, d);
    }
    return {positions, colour: colour("#dff653")};
}

async function upload(part, posed = part, paint) {
    const vao = gl.createVertexArray();
    gl.bindVertexArray(vao);
    for (const [index, width, data] of [[0, 3, part.positions.flat()], [1, 3, posed.positions.flat()],
        [2, 2, part.uv || Array(part.positions.length * 2).fill(0)]]) {
        gl.bindBuffer(gl.ARRAY_BUFFER, gl.createBuffer());
        gl.bufferData(gl.ARRAY_BUFFER, new Float32Array(data), gl.STATIC_DRAW);
        gl.vertexAttribPointer(index, width, gl.FLOAT, false, 0, 0);
        gl.enableVertexAttribArray(index);
    }
    const map = part.material?.baseColorTexture;
    let texture;
    if (map) {
        const bitmap = await createImageBitmap(part.image(map.index));
        texture = gl.createTexture();
        gl.bindTexture(gl.TEXTURE_2D, texture);
        gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, gl.RGBA, gl.UNSIGNED_BYTE, bitmap);
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR);
        bitmap.close();
    }
    return {vao, texture, count: part.positions.length, paint: paint || part.colour ||
        (part.material?.baseColorFactor || [1, 1, 1]).slice(0, 3).map(v => Math.pow(v, 1 / 2.2))};
}

async function playCourt() {
    check(gl, "WebGL2 is unavailable");
    const uniforms = programForCourt();
    gl.uniformMatrix4fv(uniforms.camera, false, viewProjection());
    const court = await Promise.all(stadium().map(part => upload(part)));
    const ballShape = await upload(ballGeometry());
    const raw = Uint8Array.from(atob(inputs.playerGlb), c => c.charCodeAt(0));
    check(await glbHash(raw) === inputs.playerSha256, "Player GLB failed its accepted digest");
    const asset = decode(raw);
    const rest = skinPrimitives(asset.doc, asset.read, false);
    const posed = skinPrimitives(asset.doc, asset.read, true);
    const held = await socketAttachment(rest);
    const heldPosed = await socketAttachment(posed);
    const racket = await Promise.all(held.primitives.map((part, index) => upload(part, heldPosed.primitives[index])));
    async function team(teamPaint) {
        return Promise.all(rest.primitives.map((part, index) => upload(part, posed.primitives[index],
            part.materialName === "Court blue" ? colour(teamPaint) : colour(inputs.teams.trim))));
    }
    const near = await team(inputs.teams["near-player"]), far = await team(inputs.teams["far-player"]);
    function draw(group, model, swing) {
        gl.uniformMatrix4fv(uniforms.model, false, model);
        gl.uniform1f(uniforms.swing, swing);
        for (const part of group) {
            gl.bindVertexArray(part.vao);
            gl.uniform3fv(uniforms.paint, part.paint);
            gl.uniform1i(uniforms.mapped, part.texture ? 1 : 0);
            gl.bindTexture(gl.TEXTURE_2D, part.texture || null);
            gl.drawArrays(gl.TRIANGLES, 0, part.count);
        }
    }
    function frame(state) {
        gl.clearColor(.15, .24, .29, 1);
        gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT);
        draw(court, at(0, 0, 0), 0);
        draw([ballShape], at(state.ball.x, state.ball.y, state.ball.z), 0);
        const nearAt = at(state.player.x, 0, state.player.z, Math.PI);
        const farAt = at(state.opponent.x, 0, state.opponent.z);
        draw(near, nearAt, state.player.swing);
        draw(far, farAt, state.opponent.swing);
        draw(racket, nearAt, state.player.swing);
        draw(racket, farAt, state.opponent.swing);
        const {playerLabel: leftScore, opponentLabel: rightScore} = state.score;
        document.querySelector("#near-score").textContent = leftScore;
        document.querySelector("#far-score").textContent = rightScore;
        if (statusText.textContent !== state.status) statusText.textContent = state.status;
    }
    return {frame, hashes: {player: inputs.playerSha256, racket: held.report.glbSha256}};
}

playCourt().then(({frame, hashes}) => {
    const game = createTennisGame();
    const movement = new Set(["ArrowLeft", "ArrowRight", "ArrowUp", "ArrowDown", "w", "a", "s", "d"]);
    addEventListener("keydown", event => {
        if (movement.has(event.key) || event.code === "Space" || event.key === "Enter") {
            event.preventDefault();
            game.keyDown(event.key);
        }
    });
    addEventListener("keyup", event => game.keyUp(event.key));
    addEventListener("blur", () => [...movement, " ", "Enter"].forEach(key => game.keyUp(key)));
    document.querySelector("#restart").addEventListener("click", () => {
        game.keyDown("Enter");
        game.keyUp("Enter");
    });
    if (typeof checkPlayableTennis === "function") {
        checkPlayableTennis({game, hashes, canvas, frame: state => {
            frame(state);
            check(gl.getError() === gl.NO_ERROR, "WebGL2 reported a draw error");
        }});
        return;
    }
    let last;
    function tick(now) {
        game.step(last === undefined ? 0 : Math.min((now - last) / 1000, .05));
        last = now;
        frame(game.state);
        requestAnimationFrame(tick);
    }
    requestAnimationFrame(tick);
}).catch(error => {
    statusText.textContent = error.message;
    document.querySelector("#proof").dataset.error = error.message;
});
