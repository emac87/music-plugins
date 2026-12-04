// Presets. A SHOW replaces the whole project and is there to show a feature off; a LOOK changes
// only what the selected surface shows (its source, effects and reactions), not where it sits.
//
// Shows are written as plain descriptions and turned into real surfaces by app.js (see buildShow):
//   kind   quad | tri | circle | free | outline
//   box    [left, top, right, bottom] in output space (0..1), or pts for odd shapes / outlines
//   src    { visual, speed, react, scale, c1, c2, drive, type }   (colours default to the visual's own)
//   fx, mods, grid, edge, follow, line, blend, opacity   as in the editor
//   bend   how far the top and bottom edges bow (mesh warp)

const frame = [[.02, .03], [.98, .03], [.98, .97], [.02, .97]];
const house = [[.2, .92], [.2, .46], [.5, .17], [.8, .46], [.8, .92]];

export const SHOWS = [
  { id: 'neon-club', name: 'Neon Club', tags: ['Music'], bpm: 124,
    about: 'A neon city across the whole output, spectrum bars on both sides and a chasing light frame. Everything follows the music.',
    surfaces: [
      { name: 'City', box: [0, 0, 1, 1], src: { visual: 'neoncity', react: .8 } },
      { name: 'Bars left', box: [.03, .58, .2, .95], blend: 'add', src: { visual: 'bars', react: 1 } },
      { name: 'Bars right', box: [.8, .58, .97, .95], blend: 'add', src: { visual: 'bars', react: 1 }, fx: { mirror: 1 } },
      { name: 'Frame', kind: 'outline', pts: frame, line: { style: 'chase', width: 7, color: '#27e6ff', color2: '#ff2bb5', speed: 1.2, react: 'beat', amt: .6 } },
    ] },
  { id: 'christmas-house', name: 'Christmas House', tags: ['Holiday', 'Outline', 'Grid'], bpm: 96,
    about: 'A roofline traced in red and green, snow falling behind it, twinkle lights in the windows and a candy-cane door.',
    surfaces: [
      { name: 'Snow', box: [0, 0, 1, 1], opacity: .9, src: { visual: 'snow', speed: .8 } },
      { name: 'Windows', box: [.28, .54, .72, .7], src: { visual: 'lights', react: .6, scale: .35 }, grid: { cols: 2, rows: 1, gap: .22, mode: 1 } },
      { name: 'Door', box: [.45, .73, .55, .92], src: { visual: 'candy' } },
      { name: 'Star', kind: 'circle', box: [.465, .06, .535, .185], src: { visual: 'solid', c1: '#ffd23f' }, mods: [{ src: 'beat', target: 'bri', amt: .8 }] },
      { name: 'Roofline', kind: 'outline', pts: house, line: { style: 'pulse', width: 10, glow: .8, color: '#ff2a2a', color2: '#1dff6b', speed: .6, closed: false } },
    ] },
  { id: 'haunted-house', name: 'Haunted House', tags: ['Holiday', 'Outline', 'Grid'], bpm: 90,
    about: 'Lightning behind the house, ghosts in six window panes, flames along the ground and eyes in the dark.',
    surfaces: [
      { name: 'Storm', box: [0, 0, 1, 1], opacity: .75, src: { visual: 'lightning', react: .7 } },
      { name: 'Windows', box: [.27, .5, .73, .78], src: { visual: 'ghosts', scale: 1.6 }, grid: { cols: 3, rows: 2, gap: .2, mode: 1 } },
      { name: 'Eyes', kind: 'circle', box: [.04, .08, .22, .4], src: { visual: 'eyes', c1: '#ff3b1f', react: .8 } },
      { name: 'Flames', box: [0, .8, 1, 1], blend: 'add', src: { visual: 'flames', react: .7 } },
      { name: 'House', kind: 'outline', pts: house, line: { style: 'draw', width: 8, glow: .9, color: '#ff8a1f', color2: '#7a2bff', speed: 1.4, closed: false } },
    ] },
  { id: 'window-wall', name: 'Window Wall', tags: ['Grid'], bpm: 110,
    about: 'One picture split across twelve panes with gaps, like a wall of windows. The colours drift with the bass.',
    surfaces: [
      { name: 'Wall', box: [.08, .1, .92, .9], src: { visual: 'plasma', scale: .8 }, grid: { cols: 4, rows: 3, gap: .1, mode: 0 }, mods: [{ src: 'bass', target: 'hue', amt: .5 }] },
    ] },
  { id: 'kaleidoscope', name: 'Kaleidoscope', tags: ['Effects', 'Music'], bpm: 120,
    about: 'A spinning eight-way kaleidoscope in a circle that zooms on the bass. Shows the picture effects.',
    surfaces: [
      { name: 'Kaleidoscope', kind: 'circle', box: [.22, .03, .78, .97], src: { visual: 'plasma', speed: 1.3 }, fx: { kal: 8, spin: .35, hueSpin: .5 }, mods: [{ src: 'bass', target: 'zoom', amt: .6 }, { src: 'beat', target: 'edge', amt: .5 }] },
    ] },
  { id: 'midi-band', name: 'Band on MIDI Channels', tags: ['MIDI'],
    about: 'Four circles, each lit by its own MIDI channel: drums on 10, bass on 1, vocals on 2, keys on 3. Dim until notes arrive.',
    surfaces: [
      { name: 'Drums (ch 10)', kind: 'circle', box: [.03, .3, .25, .7], src: { visual: 'rings', react: 1, drive: 'ch10', c1: '#ff2bb5' }, mods: [{ src: 'ch10', target: 'op', amt: .8 }] },
      { name: 'Bass (ch 1)', kind: 'circle', box: [.27, .3, .49, .7], src: { visual: 'rings', react: 1, drive: 'ch1', c1: '#27e6ff' }, mods: [{ src: 'ch1', target: 'op', amt: .8 }] },
      { name: 'Vocals (ch 2)', kind: 'circle', box: [.51, .3, .73, .7], src: { visual: 'rings', react: 1, drive: 'ch2', c1: '#ffd23f' }, mods: [{ src: 'ch2', target: 'op', amt: .8 }] },
      { name: 'Keys (ch 3)', kind: 'circle', box: [.75, .3, .97, .7], src: { visual: 'rings', react: 1, drive: 'ch3', c1: '#1dff6b' }, mods: [{ src: 'ch3', target: 'op', amt: .8 }] },
    ] },
  { id: 'dj-booth', name: 'DJ Booth', tags: ['Music', 'Warp', 'Outline'], bpm: 126,
    about: 'A booth front leaning away from you with spectrum bars, a waveform strip on top and flashing triangles either side.',
    surfaces: [
      { name: 'Booth front', pts: [[.22, .6], [.78, .6], [.12, .95], [.88, .95]], src: { visual: 'bars', react: 1 } },
      { name: 'Waveform', box: [.22, .49, .78, .58], src: { visual: 'scope', react: .9 } },
      { name: 'Flash left', kind: 'tri', box: [.02, .12, .2, .5], src: { visual: 'strobe', react: 1, c1: '#ff2bb5' } },
      { name: 'Flash right', kind: 'tri', box: [.8, .12, .98, .5], src: { visual: 'strobe', react: 1, c1: '#27e6ff' } },
      { name: 'Booth edge', kind: 'outline', pts: [[.22, .6], [.78, .6], [.88, .95], [.12, .95]], line: { style: 'chase', width: 6, color: '#ffd23f', speed: 1.5, react: 'beat', amt: .5 } },
    ] },
  { id: 'curved-screen', name: 'Curved Screen', tags: ['Warp'], bpm: 118,
    about: 'A tunnel bent around a curved surface with a five-by-three grid of warp points. Drag the points to fit a real curve.',
    surfaces: [
      { name: 'Curved screen', box: [.08, .22, .92, .8], bend: .1, src: { visual: 'tunnel', speed: 1.2, react: .6 } },
    ] },
  { id: 'two-projectors', name: 'Two Projectors', tags: ['Edge blend'],
    about: 'Two halves that overlap in the middle, each faded out along the join so the overlap is not twice as bright.',
    surfaces: [
      { name: 'Left projector', box: [0, .15, .58, .85], src: { visual: 'gradient', c1: '#ff3d81', c2: '#1b2cff' }, edge: { r: .28, gamma: 1.8 } },
      { name: 'Right projector', box: [.42, .15, 1, .85], src: { visual: 'gradient', c1: '#ff3d81', c2: '#1b2cff' }, edge: { l: .28, gamma: 1.8 } },
    ] },
  { id: 'camera-spotlight', name: 'Live Camera Spotlight', tags: ['Camera', 'Follow'],
    about: 'Your camera fills the output with a spotlight and ring that follow whatever is moving. Asks for the camera.',
    surfaces: [
      { name: 'Camera', box: [0, 0, 1, 1], src: { type: 'camera', fit: 'cover' }, follow: { mode: 'spot', size: .24, amt: 1 } },
      { name: 'Camera ring', box: [0, 0, 1, 1], blend: 'add', src: { type: 'camera', fit: 'cover' }, fx: { edge: 1 }, follow: { mode: 'ring', size: .24, amt: 1.2, color: '#27e6ff' }, opacity: .6 },
    ] },
  { id: 'glitch-storm', name: 'Glitch Storm', tags: ['Effects', 'Music'], bpm: 130,
    about: 'Lightning that tears and breaks into blocks on every beat, inside a rainbow zigzag.',
    surfaces: [
      { name: 'Storm', box: [0, 0, 1, 1], src: { visual: 'lightning', react: 1 }, fx: { split: .3, pix: .12 }, mods: [{ src: 'beat', target: 'split', amt: .9 }, { src: 'beat', target: 'pix', amt: .5 }] },
      { name: 'Zigzag', kind: 'outline', pts: [[.05, .85], [.2, .15], [.35, .85], [.5, .15], [.65, .85], [.8, .15], [.95, .85]], line: { style: 'rainbow', width: 6, speed: 2, closed: false, react: 'level', amt: .6 } },
    ] },
  { id: 'auto-show', name: 'Auto Show', tags: ['Scenes', 'Cue list'], bpm: 120, play: true,
    about: 'Three surfaces that change look every eight beats from a looping cue list. Shows scenes, fades and cues.',
    surfaces: [
      { name: 'Left', box: [.04, .2, .32, .8], src: { visual: 'plasma' } },
      { name: 'Middle', kind: 'circle', box: [.36, .2, .64, .8], src: { visual: 'rings', react: .8 } },
      { name: 'Right', box: [.68, .2, .96, .8], src: { visual: 'stripes' } },
    ],
    scenes: [
      { name: 'Warm up', looks: [{ src: { visual: 'plasma' } }, { src: { visual: 'rings', react: .8 } }, { src: { visual: 'stripes' } }] },
      { name: 'Build', looks: [{ src: { visual: 'tunnel' }, fx: { hueSpin: .4 } }, { src: { visual: 'neoncity', react: .8 } }, { src: { visual: 'tunnel' }, fx: { mirror: 1, hueSpin: .4 } }] },
      { name: 'Drop', looks: [{ src: { visual: 'strobe', react: 1, c1: '#ff2bb5' } }, { src: { visual: 'plasma', speed: 2 }, fx: { kal: 6, spin: .5 } }, { src: { visual: 'strobe', react: 1, c1: '#27e6ff' } }] },
    ],
    cues: [{ scene: 0, beats: 8, fade: 1 }, { scene: 1, beats: 8, fade: 1 }, { scene: 2, beats: 8, fade: .5 }] },
];

export const LOOKS = [
  { id: 'neon-kaleido', name: 'Neon kaleidoscope', about: 'Six-way kaleidoscope with cycling colours; zooms on the bass.', src: { visual: 'plasma', speed: 1.2 }, fx: { kal: 6, hueSpin: .6 }, mods: [{ src: 'bass', target: 'zoom', amt: .5 }] },
  { id: 'fire-glitch', name: 'Fire glitch', about: 'Flames that tear apart on the beat.', src: { visual: 'flames', react: .7 }, fx: { split: .25 }, mods: [{ src: 'beat', target: 'split', amt: .8 }] },
  { id: 'rainbow-mirror', name: 'Rainbow mirror', about: 'A slow-turning rainbow mirrored four ways.', src: { visual: 'rainbow' }, fx: { mirror: 3, spin: .2 } },
  { id: 'pixel-plasma', name: 'Pixel plasma', about: 'Chunky pixels that get bigger as the music gets louder.', src: { visual: 'plasma' }, fx: { pix: .4 }, mods: [{ src: 'level', target: 'pix', amt: .4 }] },
  { id: 'tunnel-rush', name: 'Tunnel rush', about: 'A fast tunnel that lunges forward on the bass.', src: { visual: 'tunnel', speed: 2, react: .8 }, mods: [{ src: 'bass', target: 'zoom', amt: .8 }] },
  { id: 'bass-pulse', name: 'Bass pulse', about: 'Rings that brighten and swell with the low end.', src: { visual: 'rings', react: 1 }, mods: [{ src: 'bass', target: 'bri', amt: 1 }, { src: 'beat', target: 'zoom', amt: .3 }] },
  { id: 'spectrum', name: 'Spectrum', about: 'Classic bars that follow the music.', src: { visual: 'bars', react: 1 } },
  { id: 'snow-globe', name: 'Snow globe', about: 'Snow with a gentle wobble.', src: { visual: 'snow', speed: .8 }, fx: { wave: .2 } },
  { id: 'edge-glow', name: 'Edge glow', about: 'Only the outlines of the picture, in drifting colours. Good on video and camera.', keepSource: true, fx: { edge: .9, hueSpin: .3 } },
  { id: 'strobe-gate', name: 'Strobe gate', about: 'Dark between beats, a hard flash on each one.', src: { visual: 'strobe', react: 1 }, mods: [{ src: 'beat', target: 'op', amt: 1 }] },
  { id: 'starfield', name: 'Starfield drift', about: 'Slow stars for ceilings and backdrops.', src: { visual: 'stars', speed: .6, scale: 1.5 } },
  { id: 'neon-city', name: 'Neon city', about: 'The skyline and grid road from the Cyberattack demo.', src: { visual: 'neoncity', react: .8 } },
  { id: 'candy-spin', name: 'Candy spin', about: 'Candy stripes folded four ways and spinning.', src: { visual: 'candy' }, fx: { kal: 4, spin: .3 } },
  { id: 'clean', name: 'Clean', about: 'Switches every effect and reaction off, keeping what the surface shows.', keepSource: true, fx: {}, mods: [] },
];
