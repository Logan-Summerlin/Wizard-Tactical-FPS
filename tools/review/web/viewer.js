// The 3D stage of the weapon and character pages: loads the game's own .glb models and draws them with the cel shader
// of shaders/model.glsl (model_skin_cel), in the neutral light modelview uses. The numbers below are those of
// engine/render/model.cpp; change them together. Needs three.js with GLTFLoader and OrbitControls.
"use strict";

const UNIT = 1 / 39.3701;                     // one engine unit in the metres of a .glb
const FPS = 30;                               // every clip is authored at 30 frames a second
const TEAM_ALBEDO = 255 / 196, SELF_ILLUM = 1.25, LIGHT_FLOOR = 0.45, RIM_EXPONENT = 2;
const INK_PIXELS = 2.1, INK_LINES = 720, INK_MAX = 0.42 * UNIT;
const FIRST_PERSON_FOV = 68;                  // viewmodel_fov, horizontal
const BACKDROPS = { dark: 0x3a3542, mid: 0x8d8794, bright: 0xd9d4cc };

const CEL_VERTEX = `
#include <common>
#include <skinning_pars_vertex>
attribute float _outline;   // 0 = surface, else the share of the line's thickness
uniform vec2 ink;
varying vec2 v_uv;
varying vec3 v_normal;
varying vec4 v_eye;         // xyz from the surface to the eye, w 1 = ink line
void main() {
  #include <beginnormal_vertex>
  #include <skinbase_vertex>
  #include <skinnormal_vertex>
  #include <begin_vertex>
  #include <skinning_vertex>
  vec3 wp = (modelMatrix * vec4(transformed, 1.0)).xyz;
  vec3 wn = normalize(mat3(modelMatrix) * objectNormal);
  vec3 to_eye = cameraPosition - wp;
  if (_outline > 0.0) wp += wn * min(ink.x * length(to_eye), ink.y) * _outline;
  gl_Position = projectionMatrix * viewMatrix * vec4(wp, 1.0);
  v_uv = uv;
  v_normal = wn;
  v_eye = vec4(to_eye, _outline > 0.0 ? 1.0 : 0.0);
}`;

const CEL_FRAGMENT = `
uniform sampler2D albedo_map, mp_map;
uniform vec4 team;
uniform vec3 rim_color;
uniform float light_floor;
varying vec2 v_uv;
varying vec3 v_normal;
varying vec4 v_eye;
float cel_step(float edge, float x) {
  float w = max(fwidth(x), 0.004);
  return clamp((x - edge) / w + 0.5, 0.0, 1.0);
}
void main() {
  vec3 albedo = texture2D(albedo_map, v_uv).rgb;
  vec4 mp = texture2D(mp_map, v_uv);
  vec3 base = albedo * mix(vec3(1.0), team.rgb, mp.b * team.a);
  vec3 n = normalize(v_normal), v = normalize(v_eye.xyz);
  float is_line = step(0.5, v_eye.w);
  vec3 light = vec3(0.0, 1.0, 0.0);                             // kNeutralLightSample: half ambient, half from above
  vec3 level = max(vec3(0.5 + 0.5 * 0.8), vec3(light_floor));
  float lit = cel_step(-0.06, dot(n, light) + (mp.a - 0.5) * 2.0);
  vec3 shade = base * mix(vec3(0.80, 0.74, 0.90), base, 0.28);
  vec3 c = mix(shade, base, max(lit, is_line)) * level;
  float rim = cel_step(0.42, pow(1.0 - clamp(dot(n, v), 0.0, 1.0), ${RIM_EXPONENT.toFixed(1)})) * (1.0 - is_line);
  c += rim_color * rim * (0.35 + 0.65 * lit);
  float glint = pow(max(dot(n, normalize(light + v)), 0.0), 26.0);
  c += level * mp.r * 0.55 * cel_step(1.02 - 0.55 * mp.r, glint) * step(0.2, mp.r) * (1.0 - is_line);
  gl_FragColor = vec4(mix(c, base * ${SELF_ILLUM.toFixed(2)}, mp.g), 1.0);
}`;

class Stage {
  // `canvas` fills its parent. teams: mask and rim colour by team. on_time() is called when
  // the shown moment changes.
  constructor(canvas, teams, on_time) {
    this.teams = teams;
    this.canvas = canvas;
    this.on_time = on_time;
    this.renderer = new THREE.WebGLRenderer({ canvas, antialias: true, preserveDrawingBuffer: false });
    this.renderer.setPixelRatio(Math.min(devicePixelRatio || 1, 2));
    this.renderer.outputEncoding = THREE.LinearEncoding;        // the game shades in gamma space, texels as they are
    this.scene = new THREE.Scene();
    this.orbit_camera = new THREE.PerspectiveCamera(32, 1, 0.02, 60);
    this.eye_camera = new THREE.PerspectiveCamera(40, 1, UNIT, 512 * UNIT);
    this.eye_camera.up.set(0, 1, 0);
    this.eye_camera.lookAt(0, 0, 1);                            // a viewmodel's origin is the eye, +Z is ahead
    this.controls = new THREE.OrbitControls(this.orbit_camera, canvas);
    this.controls.enableDamping = true;
    this.controls.dampingFactor = 0.12;
    this.floor = new THREE.Mesh(new THREE.CircleGeometry(0.62, 64),
      new THREE.MeshBasicMaterial({ color: 0x1d1626, transparent: true, opacity: 0.16, depthWrite: false }));
    this.floor.rotation.x = -Math.PI / 2;
    this.scene.add(this.floor);
    this.ink = new THREE.Vector2();
    this.loaded = new Map();
    this.shown = [];
    this.first_person = false;
    this.playing = !matchMedia("(prefers-reduced-motion: reduce)").matches;
    this.speed = 1;
    this.loop = true;
    this.turntable = false;
    this.time = 0;
    this.length = 0;
    this.backdrop("mid");
    this.clock = new THREE.Clock();
    this.size_observer = new ResizeObserver(() => this.resize());
    this.size_observer.observe(canvas.parentElement);
    this.resize();
    this.renderer.setAnimationLoop(() => this.frame());
  }

  backdrop(name) { this.scene.background = new THREE.Color(BACKDROPS[name]); }

  resize() {
    const { clientWidth: w, clientHeight: h } = this.canvas.parentElement;
    if (!w || !h) return;
    this.renderer.setSize(w, h, false);
    this.orbit_camera.aspect = this.eye_camera.aspect = w / h;
    this.eye_camera.fov = 2 * Math.atan(Math.tan(FIRST_PERSON_FOV * Math.PI / 360) / (w / h)) * 180 / Math.PI;
    this.orbit_camera.updateProjectionMatrix();
    this.eye_camera.updateProjectionMatrix();
  }

  // The glTF of `path` with its materials replaced; loaded once.
  load(path, on_bytes) {
    if (!this.loaded.has(path)) {
      const job = new Promise((done, fail) => new THREE.GLTFLoader().load(path, done,
        (e) => on_bytes?.(e.loaded), () => fail(new Error(`${path} did not load`)))).then((gltf) => this.dress(gltf));
      job.catch(() => this.loaded.delete(path));
      this.loaded.set(path, job);
    }
    return this.loaded.get(path);
  }

  dress(gltf) {
    gltf.scene.traverse((node) => {
      if (!node.isMesh) return;
      node.frustumCulled = false;
      if (/lod[12]$/i.test(node.name)) { node.visible = false; return; }
      const { map: albedo, emissiveMap: mp } = node.material;     // catalogue.py puts the multipurpose map there
      for (const texture of [albedo, mp]) {
        texture.encoding = THREE.LinearEncoding;
        texture.anisotropy = 8;
        texture.needsUpdate = true;
      }
      const uniforms = { albedo_map: { value: albedo }, mp_map: { value: mp }, ink: { value: this.ink },
        team: { value: new THREE.Vector4() }, rim_color: { value: new THREE.Vector3() }, light_floor: { value: 0 } };
      node.material = new THREE.ShaderMaterial({ uniforms, vertexShader: CEL_VERTEX, fragmentShader: CEL_FRAGMENT });
      node.material.extensions.derivatives = true;
    });
    return gltf;
  }

  // Shows `gltf` alone; returns the camera it is seen with: `view` (see look), "fit" to put its middle into the middle of
  // the stage as large as it goes, or null to leave the camera. held: {gltf, bone, offset in engine units (forward, left, up)} is put into its hand.
  show(gltf, { team = null, first_person = false, held = null, view = null } = {}) {
    for (const node of this.shown) node.parent.remove(node);
    this.shown = [gltf.scene];
    this.first_person = first_person;
    this.floor.visible = !first_person && gltf.animations.length > 0;
    this.scene.add(gltf.scene);
    const look = this.teams[team];
    gltf.scene.traverse(({ material }) => {
      if (!material?.uniforms) return;
      if (look) material.uniforms.team.value.set(...look.mask.map((v) => v * TEAM_ALBEDO), 1);
      if (look) material.uniforms.rim_color.value.set(...look.rim);
      material.uniforms.light_floor.value = look ? LIGHT_FLOOR : 0;
    });
    if (held) {
      const [forward, left, up] = held.offset;
      held.gltf.scene.position.set(left * UNIT, up * UNIT, forward * UNIT);
      gltf.scene.getObjectByName(held.bone).add(held.gltf.scene);
      this.shown.push(held.gltf.scene);
    }
    this.clips = Object.fromEntries(gltf.animations.map((c) => [c.name, c]));
    this.mixer = new THREE.AnimationMixer(gltf.scene);
    this.length = 0;
    this.controls.enabled = !first_person;
    if (view === "fit") {
      gltf.scene.position.set(0, 0, 0);
      const ball = new THREE.Box3().setFromObject(gltf.scene).getBoundingSphere(new THREE.Sphere());
      gltf.scene.position.copy(ball.center).negate();
      const distance = 0.75 * ball.radius / Math.sin(this.orbit_camera.fov * Math.PI / 360) / UNIT;     // wider than high
      view = { angle: 90, distance, height: distance * 0.12, target: 0 };
    }
    if (view) this.look(view);
    return view;
  }

  // Orbit camera: degrees round the model (0 = its front), distance, height of the camera and of the point looked at,
  // in engine units.
  look({ angle, distance, height, target }) {
    const a = angle * Math.PI / 180;
    this.controls.target.set(0, target * UNIT, 0);
    this.orbit_camera.position.set(Math.sin(a) * distance * UNIT, height * UNIT, Math.cos(a) * distance * UNIT);
    this.controls.update();
  }

  play(name, at = 0) {
    this.mixer.stopAllAction();
    const clip = this.clips[name];
    this.length = clip ? clip.duration : 0;
    if (clip) this.mixer.clipAction(clip).setLoop(THREE.LoopOnce).play().clampWhenFinished = true;
    this.seek(at);
  }

  seek(seconds) {
    this.time = Math.max(0, Math.min(seconds, this.length));
    // Just short of the end, or the mixer finishes the action.
    this.mixer?.setTime(Math.min(this.time, Math.max(0, this.length - 1e-4)));
    this.on_time?.();
  }

  frame() {
    const dt = Math.min(this.clock.getDelta(), 0.1);
    if (this.playing && this.length) {
      let t = this.time + dt * this.speed;
      if (t >= this.length) {
        t = this.loop ? t % this.length : this.length;
        if (!this.loop) this.on_end?.();
      }
      this.seek(t);
    }
    this.controls.autoRotate = this.turntable;
    if (!this.first_person) this.controls.update();
    const camera = this.first_person ? this.eye_camera : this.orbit_camera;
    this.ink.set(INK_PIXELS * 2 * Math.tan(camera.fov * Math.PI / 360) / INK_LINES, INK_MAX);
    this.renderer.render(this.scene, camera);
  }
}
