// Fixed, reproducible camera viewpoints for before/after comparison.
// Open one with ?shot=<name>; the plan view is ?top.
export const VIEWS: Record<string, [x: number, z: number, yaw: number, pitch: number]> = {
  main: [0.15, 0.9, -0.2, -0.035], // main open interior (default start)
  partitions: [-30, 30, 0.8, 0], // irregular partition area
  'arcade-entrance': [-23.6, -1.05, 1.5708, -0.02], // arcade seen from its east opening
  'arcade-center': [-36.0, -1.05, 1.5708, 0], // down the middle of the arcade
  pillars: [21.2, 13.3, -2.36, 0], // pillar hall from its south-west corner
  dark: [40, -40, 2.62, 0], // inside the unlit section, looking back toward light
  reverse: [1, -8, 3.14, 0], // main interior, looking back toward the start
};
