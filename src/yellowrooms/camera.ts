// Free first-person spectator: WASD + mouse look, fixed eye height, no collision,
// no head-bob, no sprint, no jump. Esc releases the pointer (browser default).
import * as THREE from 'three';

export const EYE = 1.62;
const SPEED = 3.0; // m/s
const SENS = 0.0021;

export class Spectator {
  yaw = 0;
  pitch = 0;
  locked = false;
  private keys = new Set<string>();
  private vel = new THREE.Vector3();

  constructor(private cam: THREE.PerspectiveCamera, dom: HTMLElement, onLock: (locked: boolean) => void) {
    dom.addEventListener('click', () => {
      if (!this.locked) dom.requestPointerLock();
    });
    document.addEventListener('pointerlockchange', () => {
      this.locked = document.pointerLockElement === dom;
      if (!this.locked) this.keys.clear();
      onLock(this.locked);
    });
    document.addEventListener('mousemove', (e) => {
      if (!this.locked) return;
      this.yaw -= e.movementX * SENS;
      this.pitch = Math.max(-1.5, Math.min(1.5, this.pitch - e.movementY * SENS));
    });
    window.addEventListener('keydown', (e) => {
      if (['KeyW', 'KeyA', 'KeyS', 'KeyD'].includes(e.code)) this.keys.add(e.code);
    });
    window.addEventListener('keyup', (e) => this.keys.delete(e.code));
    window.addEventListener('blur', () => this.keys.clear());
  }

  set(x: number, z: number, yaw: number, pitch: number) {
    this.cam.position.set(x, EYE, z);
    this.yaw = yaw;
    this.pitch = pitch;
    this.vel.set(0, 0, 0);
    this.apply();
  }

  update(dt: number) {
    const f = (this.keys.has('KeyW') ? 1 : 0) - (this.keys.has('KeyS') ? 1 : 0);
    const s = (this.keys.has('KeyD') ? 1 : 0) - (this.keys.has('KeyA') ? 1 : 0);
    const sy = Math.sin(this.yaw), cy = Math.cos(this.yaw);
    const target = new THREE.Vector3(-sy * f + cy * s, 0, -cy * f - sy * s);
    if (target.lengthSq() > 0) target.normalize().multiplyScalar(SPEED);
    this.vel.lerp(target, 1 - Math.exp(-dt * 14));
    this.cam.position.addScaledVector(this.vel, dt);
    this.cam.position.y = EYE;
    this.apply();
  }

  private apply() {
    this.cam.rotation.set(this.pitch, this.yaw, 0, 'YXZ');
  }
}
