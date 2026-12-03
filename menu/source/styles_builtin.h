// Made by tools/embed_styles.py from styles/: not to be edited.
#pragma once

struct BuiltinStyle {
    const char* id;
    const char* json;
    const char* layout;
};

inline const BuiltinStyle kBuiltinStyles[] = {
    {"showroom",
     R"NX2STYLE({
  "name": "Showroom",
  "author": "nx2-flow",
  "description": "A row of cases, each turned towards the one in the middle.",
  "native": "showroom",
  "endless": true
}
)NX2STYLE",
     R"NX2STYLE(// Showroom (nx2-flow's own style): A row of cases, each turned towards the one in the middle.
// layout(ctx) gives each game drawn: where its middle is, how tall, how it is turned. docs/wiki/Styles.md has the rest.

// What every one of the menu's flows shares: the places to draw, each game's distance from the selected one, and its hover.
function places(ctx, reach) {
  var out = [], c = Math.round(ctx.position);
  for (var k = -reach; k <= reach; k++) {
    var place = c + k;
    if (!ctx.loop && (place < 0 || place >= ctx.count)) continue;
    var d = place - ctx.position;
    out.push({ place: place, d: d, ad: Math.abs(d), s: d < 0 ? -1 : 1 });
  }
  return out;
}
function bob(ctx, p, H) {
  // the games that are not selected hover, each to its own beat
  var away = Math.min(p.ad, 1);
  return away * H * 0.014 * (1 + Math.sin(ctx.time * 1.7 + p.place * 1.9));
}

function layout(ctx) {
  var H = ctx.caseHeight, W = H * 0.615, out = [];
  var list = places(ctx, ctx.gpu ? 7 : 3);
  for (var i = 0; i < list.length; i++) {
    var p = list[i], t = Math.min(p.ad, 1), ease = t * t * (3 - 2 * t), beyond = Math.max(0, p.ad - 1);
    var sway = Math.sin(ctx.time * 1.2 + p.place * 2.1);
    var h = H * (1 - 0.20 * ease);
    var x = ctx.centerX + p.s * W * (0.98 * ease + 0.80 * beyond);
    if (x < ctx.x - h || x > ctx.x + ctx.width + h) continue;
    out.push({ place: p.place, x: x, y: ctx.floor - h / 2 - t * H * 0.012 * (1 + sway), h: h,
               yaw: p.s * 0.66 * ease + 0.05 * sway * t, pitch: 0.06 * t,
               shade: Math.min(0.50, 0.07 * t + 0.10 * beyond), z: -p.ad });
  }
  return out;
}
)NX2STYLE"},
    {"coverflow",
     R"NX2STYLE({
  "name": "Coverflow",
  "author": "nx2-flow",
  "description": "The side covers turn away from you and close ranks.",
  "native": "coverflow",
  "endless": true
}
)NX2STYLE",
     R"NX2STYLE(// Coverflow (nx2-flow's own style): The side covers turn away from you and close ranks.
// layout(ctx) gives each game drawn: where its middle is, how tall, how it is turned. docs/wiki/Styles.md has the rest.

// What every one of the menu's flows shares: the places to draw, each game's distance from the selected one, and its hover.
function places(ctx, reach) {
  var out = [], c = Math.round(ctx.position);
  for (var k = -reach; k <= reach; k++) {
    var place = c + k;
    if (!ctx.loop && (place < 0 || place >= ctx.count)) continue;
    var d = place - ctx.position;
    out.push({ place: place, d: d, ad: Math.abs(d), s: d < 0 ? -1 : 1 });
  }
  return out;
}
function bob(ctx, p, H) {
  // the games that are not selected hover, each to its own beat
  var away = Math.min(p.ad, 1);
  return away * H * 0.014 * (1 + Math.sin(ctx.time * 1.7 + p.place * 1.9));
}

function layout(ctx) {
  var H = ctx.caseHeight, W = H * 0.615, out = [];
  var list = places(ctx, ctx.gpu ? 10 : 5);
  for (var i = 0; i < list.length; i++) {
    var p = list[i], t = Math.min(p.ad, 1), beyond = Math.max(0, p.ad - 1);
    var x = ctx.centerX + p.s * W * (1.02 * t + 0.50 * beyond);
    var h = H * (1 - 0.14 * t);
    var yaw = -p.s * 1.15 * t;
    var shade = Math.min(0.60, 0.12 * t + 0.10 * beyond);
    var lift = 0;
    if (x < ctx.x - W || x > ctx.x + ctx.width + W) continue;
    var gap = lift + bob(ctx, p, H);
    out.push({ place: p.place, x: x, y: ctx.floor - gap - h / 2, h: h, yaw: yaw, shade: shade, z: -p.ad });
  }
  return out;
}
)NX2STYLE"},
    {"shelf",
     R"NX2STYLE({
  "name": "Shelf",
  "author": "nx2-flow",
  "description": "Upright cases side by side, the outer ones turned a little towards the middle.",
  "native": "shelf",
  "endless": true
}
)NX2STYLE",
     R"NX2STYLE(// Shelf (nx2-flow's own style): Upright cases side by side, the outer ones turned a little towards the middle.
// layout(ctx) gives each game drawn: where its middle is, how tall, how it is turned. docs/wiki/Styles.md has the rest.

// What every one of the menu's flows shares: the places to draw, each game's distance from the selected one, and its hover.
function places(ctx, reach) {
  var out = [], c = Math.round(ctx.position);
  for (var k = -reach; k <= reach; k++) {
    var place = c + k;
    if (!ctx.loop && (place < 0 || place >= ctx.count)) continue;
    var d = place - ctx.position;
    out.push({ place: place, d: d, ad: Math.abs(d), s: d < 0 ? -1 : 1 });
  }
  return out;
}
function bob(ctx, p, H) {
  // the games that are not selected hover, each to its own beat
  var away = Math.min(p.ad, 1);
  return away * H * 0.014 * (1 + Math.sin(ctx.time * 1.7 + p.place * 1.9));
}

function layout(ctx) {
  var H = ctx.caseHeight, W = H * 0.615, out = [];
  var list = places(ctx, ctx.gpu ? 10 : 5);
  for (var i = 0; i < list.length; i++) {
    var p = list[i], t = Math.min(p.ad, 1), beyond = Math.max(0, p.ad - 1);
    var x = ctx.centerX + p.s * W * (0.96 * t + 0.70 * beyond);
    var h = H * (1 - 0.20 * t);
    var yaw = -p.s * 0.75 * t;
    var shade = Math.min(0.45, 0.06 * t + 0.10 * beyond);
    var lift = 0;
    if (x < ctx.x - W || x > ctx.x + ctx.width + W) continue;
    var gap = lift + bob(ctx, p, H);
    out.push({ place: p.place, x: x, y: ctx.floor - gap - h / 2, h: h, yaw: yaw, shade: shade, z: -p.ad });
  }
  return out;
}
)NX2STYLE"},
    {"carousel",
     R"NX2STYLE({
  "name": "Carousel",
  "author": "nx2-flow",
  "description": "Flat, shrinking with distance.",
  "native": "carousel",
  "endless": true
}
)NX2STYLE",
     R"NX2STYLE(// Carousel (nx2-flow's own style): Flat, shrinking with distance.
// layout(ctx) gives each game drawn: where its middle is, how tall, how it is turned. docs/wiki/Styles.md has the rest.

// What every one of the menu's flows shares: the places to draw, each game's distance from the selected one, and its hover.
function places(ctx, reach) {
  var out = [], c = Math.round(ctx.position);
  for (var k = -reach; k <= reach; k++) {
    var place = c + k;
    if (!ctx.loop && (place < 0 || place >= ctx.count)) continue;
    var d = place - ctx.position;
    out.push({ place: place, d: d, ad: Math.abs(d), s: d < 0 ? -1 : 1 });
  }
  return out;
}
function bob(ctx, p, H) {
  // the games that are not selected hover, each to its own beat
  var away = Math.min(p.ad, 1);
  return away * H * 0.014 * (1 + Math.sin(ctx.time * 1.7 + p.place * 1.9));
}

function layout(ctx) {
  var H = ctx.caseHeight, W = H * 0.615, out = [];
  var list = places(ctx, ctx.gpu ? 10 : 5);
  for (var i = 0; i < list.length; i++) {
    var p = list[i], t = Math.min(p.ad, 1), beyond = Math.max(0, p.ad - 1);
    var scale = Math.max(0.42, 1 - 0.20 * p.ad);
    var x = ctx.centerX + p.s * W * (0.94 * t + 0.74 * beyond);
    var h = H * scale;
    var yaw = 0;
    var shade = Math.min(0.55, 0.16 * p.ad);
    var lift = 0;
    if (x < ctx.x - W || x > ctx.x + ctx.width + W) continue;
    var gap = lift + bob(ctx, p, H);
    out.push({ place: p.place, x: x, y: ctx.floor - gap - h / 2, h: h, yaw: yaw, shade: shade, z: -p.ad });
  }
  return out;
}
)NX2STYLE"},
    {"arc",
     R"NX2STYLE({
  "name": "Arc",
  "author": "nx2-flow",
  "description": "Flat, rising towards the sides like the rim of a bowl.",
  "native": "arc",
  "endless": true
}
)NX2STYLE",
     R"NX2STYLE(// Arc (nx2-flow's own style): Flat, rising towards the sides like the rim of a bowl.
// layout(ctx) gives each game drawn: where its middle is, how tall, how it is turned. docs/wiki/Styles.md has the rest.

// What every one of the menu's flows shares: the places to draw, each game's distance from the selected one, and its hover.
function places(ctx, reach) {
  var out = [], c = Math.round(ctx.position);
  for (var k = -reach; k <= reach; k++) {
    var place = c + k;
    if (!ctx.loop && (place < 0 || place >= ctx.count)) continue;
    var d = place - ctx.position;
    out.push({ place: place, d: d, ad: Math.abs(d), s: d < 0 ? -1 : 1 });
  }
  return out;
}
function bob(ctx, p, H) {
  // the games that are not selected hover, each to its own beat
  var away = Math.min(p.ad, 1);
  return away * H * 0.014 * (1 + Math.sin(ctx.time * 1.7 + p.place * 1.9));
}

function layout(ctx) {
  var H = ctx.caseHeight, W = H * 0.615, out = [];
  var list = places(ctx, ctx.gpu ? 10 : 5);
  for (var i = 0; i < list.length; i++) {
    var p = list[i], t = Math.min(p.ad, 1), beyond = Math.max(0, p.ad - 1);
    var scale = Math.max(0.46, 1 - 0.16 * p.ad);
    var x = ctx.centerX + p.s * W * (0.86 * t + 0.62 * beyond);
    var h = H * scale;
    var yaw = 0;
    var shade = Math.min(0.50, 0.12 * p.ad);
    var lift = H * 0.055 * p.ad * p.ad;
    if (x < ctx.x - W || x > ctx.x + ctx.width + W) continue;
    var gap = lift + bob(ctx, p, H);
    out.push({ place: p.place, x: x, y: ctx.floor - gap - h / 2, h: h, yaw: yaw, shade: shade, z: -p.ad });
  }
  return out;
}
)NX2STYLE"},
    {"stack",
     R"NX2STYLE({
  "name": "Stack",
  "author": "nx2-flow",
  "description": "A fanned hand of cards.",
  "native": "stack",
  "endless": true
}
)NX2STYLE",
     R"NX2STYLE(// Stack (nx2-flow's own style): A fanned hand of cards.
// layout(ctx) gives each game drawn: where its middle is, how tall, how it is turned. docs/wiki/Styles.md has the rest.

// What every one of the menu's flows shares: the places to draw, each game's distance from the selected one, and its hover.
function places(ctx, reach) {
  var out = [], c = Math.round(ctx.position);
  for (var k = -reach; k <= reach; k++) {
    var place = c + k;
    if (!ctx.loop && (place < 0 || place >= ctx.count)) continue;
    var d = place - ctx.position;
    out.push({ place: place, d: d, ad: Math.abs(d), s: d < 0 ? -1 : 1 });
  }
  return out;
}
function bob(ctx, p, H) {
  // the games that are not selected hover, each to its own beat
  var away = Math.min(p.ad, 1);
  return away * H * 0.014 * (1 + Math.sin(ctx.time * 1.7 + p.place * 1.9));
}

function layout(ctx) {
  var H = ctx.caseHeight, W = H * 0.615, out = [];
  var list = places(ctx, ctx.gpu ? 10 : 5);
  for (var i = 0; i < list.length; i++) {
    var p = list[i], t = Math.min(p.ad, 1), beyond = Math.max(0, p.ad - 1);
    var scale = Math.max(0.50, 1 - 0.10 * p.ad);
    var x = ctx.centerX + p.s * W * (0.46 * t + 0.20 * beyond);
    var h = H * scale;
    var yaw = 0;
    var shade = Math.min(0.70, 0.22 * p.ad);
    var lift = 0;
    if (x < ctx.x - W || x > ctx.x + ctx.width + W) continue;
    var gap = lift + bob(ctx, p, H);
    out.push({ place: p.place, x: x, y: ctx.floor - gap - h / 2, h: h, yaw: yaw, shade: shade, z: -p.ad });
  }
  return out;
}
)NX2STYLE"},
    {"spotlight",
     R"NX2STYLE({
  "name": "Spotlight",
  "author": "nx2-flow",
  "description": "One large case, the rest small along the floor.",
  "native": "spotlight",
  "endless": true
}
)NX2STYLE",
     R"NX2STYLE(// Spotlight (nx2-flow's own style): One large case, the rest small along the floor.
// layout(ctx) gives each game drawn: where its middle is, how tall, how it is turned. docs/wiki/Styles.md has the rest.

// What every one of the menu's flows shares: the places to draw, each game's distance from the selected one, and its hover.
function places(ctx, reach) {
  var out = [], c = Math.round(ctx.position);
  for (var k = -reach; k <= reach; k++) {
    var place = c + k;
    if (!ctx.loop && (place < 0 || place >= ctx.count)) continue;
    var d = place - ctx.position;
    out.push({ place: place, d: d, ad: Math.abs(d), s: d < 0 ? -1 : 1 });
  }
  return out;
}
function bob(ctx, p, H) {
  // the games that are not selected hover, each to its own beat
  var away = Math.min(p.ad, 1);
  return away * H * 0.014 * (1 + Math.sin(ctx.time * 1.7 + p.place * 1.9));
}

function layout(ctx) {
  var H = ctx.caseHeight, W = H * 0.615, out = [];
  var list = places(ctx, ctx.gpu ? 10 : 5);
  for (var i = 0; i < list.length; i++) {
    var p = list[i], t = Math.min(p.ad, 1), beyond = Math.max(0, p.ad - 1);
    var scale = 1.18 - 0.74 * t;
    var x = ctx.centerX + p.s * W * (1.02 * t + 0.52 * beyond);
    var h = H * scale;
    var yaw = 0;
    var shade = Math.min(0.50, 0.30 * t + 0.05 * beyond);
    var lift = 0;
    if (x < ctx.x - W || x > ctx.x + ctx.width + W) continue;
    var gap = lift + bob(ctx, p, H);
    out.push({ place: p.place, x: x, y: ctx.floor - gap - h / 2, h: h, yaw: yaw, shade: shade, z: -p.ad });
  }
  return out;
}
)NX2STYLE"},
    {"bookshelf",
     R"NX2STYLE({
  "name": "Bookshelf",
  "author": "nx2-flow",
  "description": "A row of spines that never moves aside; the selected game is lifted out and turned to show its front.",
  "native": "bookshelf",
  "endless": true
}
)NX2STYLE",
     R"NX2STYLE(// Bookshelf (nx2-flow's own style): A row of spines that never moves aside; the selected game is lifted out and turned to show its front.
// layout(ctx) gives each game drawn: where its middle is, how tall, how it is turned. docs/wiki/Styles.md has the rest.

// What every one of the menu's flows shares: the places to draw, each game's distance from the selected one, and its hover.
function places(ctx, reach) {
  var out = [], c = Math.round(ctx.position);
  for (var k = -reach; k <= reach; k++) {
    var place = c + k;
    if (!ctx.loop && (place < 0 || place >= ctx.count)) continue;
    var d = place - ctx.position;
    out.push({ place: place, d: d, ad: Math.abs(d), s: d < 0 ? -1 : 1 });
  }
  return out;
}
function bob(ctx, p, H) {
  // the games that are not selected hover, each to its own beat
  var away = Math.min(p.ad, 1);
  return away * H * 0.014 * (1 + Math.sin(ctx.time * 1.7 + p.place * 1.9));
}

function mix(a, b, t) { return a + (b - a) * t; }
function layout(ctx) {
  var H = ctx.caseHeight, out = [];
  var list = places(ctx, 26);
  var seen = H * 0.80, nearer = 3.4 / (3.4 - 0.615 / 2), thick = seen * 0.105;
  for (var i = 0; i < list.length; i++) {
    var p = list[i], t = Math.min(p.ad, 1), ease = t * t * (3 - 2 * t);
    var sway = Math.sin(ctx.time * 1.2 + p.place * 2.1);
    // in its slot, a spine; out of it, held above the row, its front to the room
    var x = ctx.centerX + p.d * (thick + 3);
    if (x < ctx.x - H || x > ctx.x + ctx.width + H) continue;
    var slotY = ctx.floor - seen / 2, slotH = seen / nearer;
    var outH = H * 0.92, outY = ctx.floor - outH / 2 - seen * 0.42 - H * 0.006 * (1 + sway);
    var k = 1 - ease;
    out.push({ place: p.place, x: x, y: mix(slotY, outY, k), h: mix(slotH, outH, k), yaw: mix(-Math.PI / 2, 0, k),
               shade: mix(Math.min(0.42, 0.04 + 0.012 * p.ad), 0, k), z: -p.ad });
  }
  return out;
}
)NX2STYLE"},
    {"pile",
     R"NX2STYLE({
  "name": "Pile",
  "author": "nx2-flow",
  "description": "Cases lying flat one on another; the selected game is drawn out of the pile and stood up beside it.",
  "native": "pile",
  "endless": false
}
)NX2STYLE",
     R"NX2STYLE(// Pile (nx2-flow's own style): Cases lying flat one on another; the selected game is drawn out of the pile and stood up beside it.
// layout(ctx) gives each game drawn: where its middle is, how tall, how it is turned. docs/wiki/Styles.md has the rest.

// What every one of the menu's flows shares: the places to draw, each game's distance from the selected one, and its hover.
function places(ctx, reach) {
  var out = [], c = Math.round(ctx.position);
  for (var k = -reach; k <= reach; k++) {
    var place = c + k;
    if (!ctx.loop && (place < 0 || place >= ctx.count)) continue;
    var d = place - ctx.position;
    out.push({ place: place, d: d, ad: Math.abs(d), s: d < 0 ? -1 : 1 });
  }
  return out;
}
function bob(ctx, p, H) {
  // the games that are not selected hover, each to its own beat
  var away = Math.min(p.ad, 1);
  return away * H * 0.014 * (1 + Math.sin(ctx.time * 1.7 + p.place * 1.9));
}

function jitter(i, salt) {
  var h = Math.imul(i, 374761393) + Math.imul(salt, 668265263);
  h = Math.imul(h ^ (h >>> 13), 1274126177);
  return (((h ^ (h >>> 16)) & 0xFFFF) / 65535) * 2 - 1;
}
function mix(a, b, t) { return a + (b - a) * t; }
function layout(ctx) {
  var H = ctx.caseHeight, out = [];
  var list = places(ctx, ctx.gpu ? 14 : 9);
  var len = H * 0.80, thick = len * 0.105;
  for (var i = 0; i < list.length; i++) {
    var p = list[i], t = Math.min(p.ad, 1), ease = t * t * (3 - 2 * t);
    if (p.ad > 0.5 && p.d + 4 < -0.4) continue; // under the floor: the pile goes on, out of sight
    var sway = Math.sin(ctx.time * 1.2 + p.place * 2.1), k = 1 - ease;
    var lyingX = ctx.x + ctx.width * 0.24 + jitter(p.place, 1) * 12;
    var lyingY = ctx.floor - thick / 2 - (p.d + 4) * (thick + 1.5);
    out.push({ place: p.place, x: mix(lyingX, ctx.x + ctx.width * 0.62, k), y: mix(lyingY, ctx.floor - H / 2, k),
               h: mix(len, H, k), yaw: mix(-Math.PI / 2 + jitter(p.place, 2) * 0.05, -0.40 + 0.03 * sway, k),
               roll: mix(-Math.PI / 2, 0, k), pitch: mix(0.17, 0.05, k), shade: mix(Math.min(0.40, 0.04 + 0.03 * p.ad), 0, k),
               reflect: false, z: p.ad < 0.5 ? 1000 : p.place });
  }
  return out;
}
)NX2STYLE"},
    {"channels",
     R"NX2STYLE({
  "folders": true,
  "name": "Channels",
  "author": "nx2-flow",
  "description": "Four by three channels in grey frames on fine white lines, a curved bar with the clock and two round buttons: in the manner of a well-known home console's menu of 2006.",
  "endless": false,
  "arrange": {
    "columns": 4,
    "rows": 3
  },
  "theme": "light",
  "colors": {
    "background": "#F4F5F6",
    "text": "#4A4F55",
    "textDim": "#8A9096",
    "accent": "#34BEED",
    "surface": "#FFFFFF",
    "surfaceHi": "#FFFFFF",
    "badge": "#D9DCDF",
    "line": "#C9CDD1",
    "hintBar": "#E6E8EA"
  },
  "background": [
    {
      "type": "gradient",
      "top": "#FDFDFD",
      "bottom": "#EBECEE",
      "from": 0,
      "to": 1
    },
    {
      "type": "scanlines",
      "color": "#E6E8EA",
      "size": 4
    },
    {
      "type": "bar",
      "from": 0.815,
      "amplitude": 44,
      "flat": 0.58,
      "top": "#F7F8F9",
      "bottom": "#D3D6DA",
      "color": "#3CB9E8",
      "line": 3
    },
    {
      "type": "gradient",
      "top": "#FFFFFF00",
      "bottom": "#C9CDD180",
      "from": 0.93,
      "to": 1
    }
  ],
  "cover": {
    "reflection": false,
    "float": false,
    "case": false,
    "outline": "#34BEED"
  },
  "text": {
    "header": false,
    "host": false,
    "counter": false,
    "battery": false,
    "title": {
      "show": true,
      "y": 556,
      "size": 22
    },
    "subtitle": false,
    "clock": {
      "show": true,
      "y": 648,
      "size": 52
    },
    "texts": [
      {
        "text": "{weekday} {shortdate}",
        "x": 640,
        "y": 694,
        "size": 24,
        "color": "#8A9096",
        "align": "center"
      }
    ]
  },
  "buttons": {
    "pills": false,
    "corners": false,
    "items": [
      {
        "action": "settings",
        "x": 116,
        "y": 640,
        "size": 104,
        "shape": "circle",
        "background": "#FBFBFC",
        "color": "#3CB9E8",
        "ring": "#BFC5CB",
        "ringWidth": 4,
        "text": "nx2",
        "textSize": 30,
        "shadow": true
      },
      {
        "action": "transfer",
        "x": 1164,
        "y": 640,
        "size": 104,
        "shape": "circle",
        "background": "#FBFBFC",
        "color": "#3CB9E8",
        "ring": "#BFC5CB",
        "ringWidth": 4,
        "icon": "mail",
        "shadow": true
      },
      {
        "action": "shelf",
        "x": 236,
        "y": 672,
        "size": 42,
        "background": "#FFFFFF",
        "color": "#8A9096",
        "icon": "shelf",
        "ring": "#D3D7DB",
        "ringWidth": 2
      },
      {
        "action": "views",
        "x": 290,
        "y": 680,
        "size": 42,
        "background": "#FFFFFF",
        "color": "#8A9096",
        "icon": "search",
        "ring": "#D3D7DB",
        "ringWidth": 2
      },
      {
        "action": "start_settings",
        "x": 990,
        "y": 680,
        "size": 42,
        "background": "#FFFFFF",
        "color": "#8A9096",
        "icon": "check",
        "ring": "#D3D7DB",
        "ringWidth": 2
      },
      {
        "action": "options",
        "x": 1044,
        "y": 672,
        "size": 42,
        "background": "#FFFFFF",
        "color": "#8A9096",
        "icon": "info",
        "ring": "#D3D7DB",
        "ringWidth": 2
      },
      {
        "action": "exit",
        "x": 1240,
        "y": 34,
        "size": 40,
        "background": "#FFFFFF",
        "color": "#8A9096",
        "icon": "power",
        "ring": "#D3D7DB",
        "ringWidth": 2
      },
      {
        "action": "page_prev",
        "x": 30,
        "y": 278,
        "size": 52,
        "background": "#FFFFFF00",
        "color": "#3CB9E8",
        "icon": "left",
        "shadow": false
      },
      {
        "action": "page_next",
        "x": 1250,
        "y": 278,
        "size": 52,
        "background": "#FFFFFF00",
        "color": "#3CB9E8",
        "icon": "right",
        "shadow": false
      }
    ]
  },
  "cursor": {
    "shape": "hand",
    "size": 72,
    "player": true,
    "playerText": "P1",
    "playerColor": "#34BEED"
  }
}
)NX2STYLE",
     R"NX2STYLE(// Channels (nx2-flow's own style): Four by three channels in grey frames on fine white lines, a curved bar with the clock and two round buttons: in the manner of a well-known home console's menu of 2006.

// An arranged style's places (style.json's "arrange"): pages side by side, each a grid; a place's middle on the screen.
function placeOf(ctx, i, cellW, cellH, top) {
  var cols = ctx.pageColumns, pp = cols * ctx.pageRows;
  var page = Math.floor(i / pp), k = i % pp, r = Math.floor(k / cols), c = k % cols;
  var x = (ctx.screenWidth - cols * cellW) / 2 + cellW / 2 + c * cellW + (page - ctx.page) * ctx.screenWidth;
  return { x: x, y: top + cellH / 2 + r * cellH, page: page };
}
// A dot for each page under the grid, the page shown brighter.
function pageDots(ctx, out, y, color, colorOn) {
  var pp = ctx.pageColumns * ctx.pageRows, pages = Math.ceil(ctx.slots.length / pp), cur = Math.round(ctx.page);
  for (var p = 0; p < pages; p++) {
    var c = p === cur ? colorOn : color;
    out.push({ empty: true, place: -1, x: ctx.screenWidth / 2 + (p - (pages - 1) / 2) * 24, y: y, h: 8, aspect: 1,
               plate: { pad: 3, radius: 7, top: c, bottom: c }, z: 50 });
  }
}

// Channels: pages of four by three channels. Each is a wide grey frame with the game's picture filling it (its middle,
// "crop"); an empty place is a bare frame. Hold A on a game to move it to another place (another page too: past the edge).
function layout(ctx) {
  var out = [];
  if (!ctx.slots) return out;
  var cellW = 286, cellH = 150, th = 118, top = 52, wide = 1.84;
  for (var i = 0; i < ctx.slots.length; i++) {
    var p = placeOf(ctx, i, cellW, cellH, top);
    if (p.x < -cellW || p.x > ctx.screenWidth + cellW) continue;
    var g = ctx.slots[i], sel = i === ctx.selectedSlot;
    if (g < 0) {
      out.push({ empty: true, place: -1, slot: i, x: p.x, y: p.y, h: th, aspect: wide,
                 plate: { pad: 5, radius: 20, top: '#E4E6E9', bottom: '#D6D9DD' }, outline: sel && ctx.carrying < 0, z: 0 });
      continue;
    }
    var grow = sel ? 1.06 : 1;
    out.push({ place: g, slot: i, x: p.x, y: p.y, h: th * grow, aspect: wide, depth: 0.01, plain: true, radius: 0.13, art: 'icon',
               crop: true, reflect: false, gloss: 0.18, outline: sel && ctx.carrying < 0,
               plate: { pad: 5 * grow, radius: 20, top: '#C9CED3', bottom: '#AEB4BA' }, z: sel ? 10 : 0 });
  }
  if (ctx.carrying >= 0) {
    // the channel being moved, held above the place it would go to
    var q = placeOf(ctx, ctx.selectedSlot, cellW, cellH, top);
    out.push({ place: ctx.carrying, x: q.x, y: q.y - 10 + 4 * Math.sin(ctx.time * 5), h: th * 1.12, aspect: wide, depth: 0.01,
               plain: true, radius: 0.13, art: 'icon', crop: true, reflect: false, outline: true,
               plate: { pad: 6, radius: 22, top: '#C9CED3', bottom: '#AEB4BA' }, z: 100 });
  }
  return out;
}
)NX2STYLE"},
    {"waves",
     R"NX2STYLE({
  "name": "Waves",
  "author": "nx2-flow",
  "description": "A list down the screen over a slowly waving ribbon of light: in the manner of a well-known console's menu of 2006.",
  "endless": false,
  "navigation": {
    "type": "vertical"
  },
  "theme": "dark",
  "colors": {
    "background": "#0A1F4D",
    "text": "#FFFFFF",
    "textDim": "#B9C8E6",
    "accent": "#FFFFFF",
    "onAccent": "#0A1F4D",
    "surface": "#14306A",
    "surfaceHi": "#1D3F84",
    "badge": "#2A4E96",
    "line": "#2F5299",
    "hintBar": "#0A1F4D"
  },
  "background": [
    {
      "type": "gradient",
      "top": "#0B2563",
      "bottom": "#1C58B8",
      "from": 0,
      "to": 1
    },
    {
      "type": "selected",
      "alpha": 0.45,
      "fit": "cover",
      "images": "/nx2-flow/backgrounds",
      "fallback": "none"
    },
    {
      "type": "waves",
      "color": "#FFFFFF2E",
      "count": 3,
      "y": 0.58,
      "amplitude": 34,
      "wavelength": 620,
      "speed": 0.35,
      "thickness": 70
    },
    {
      "type": "particles",
      "color": "#FFFFFF",
      "count": 26,
      "size": [
        1,
        2.4
      ],
      "speed": 4,
      "alpha": 0.6
    }
  ],
  "cover": {
    "reflection": false,
    "float": false,
    "case": false
  },
  "text": {
    "header": false,
    "host": false,
    "counter": false,
    "title": false,
    "subtitle": false,
    "clock": {
      "show": true,
      "x": 1150,
      "y": 52,
      "size": 22
    }
  },
  "buttons": {
    "pills": [
      {
        "action": "play",
        "label": "Start"
      },
      {
        "action": "options",
        "label": "Options"
      },
      {
        "action": "shelf",
        "label": "Style"
      }
    ],
    "corners": false
  }
}
)NX2STYLE",
     R"NX2STYLE(// Waves (nx2-flow's own style): A list down the screen over a slowly waving ribbon of light: in the manner of a well-known console's menu of 2006.

// Waves: the games in a column, the selected one larger with its name and maker beside it.
function layout(ctx) {
  var out = [], x = 330, ySel = 300, small = 74, big = 120, step = 92;
  for (var i = 0; i < ctx.count; i++) {
    var d = i - ctx.position, ad = Math.abs(d);
    if (ad > 6) continue;
    var t = Math.min(ad, 1);
    var h = big + (small - big) * t;
    // (a little room round the selected one, which is larger)
    var y = ySel + d * step + (d < 0 ? -1 : 1) * ((big - small) / 2 + 14) * t;
    var alpha = Math.max(0, 1 - ad * 0.17);
    out.push({ place: i, x: x, y: y, h: h, aspect: 1, depth: 0.02, plain: true, art: 'icon', reflect: false,
               shade: Math.min(0.55, 0.12 * ad),
               label: { dx: h / 2 + 26, dy: 6 + (ad < 0.5 ? -8 : 0), size: ad < 0.5 ? 26 : 19, align: 'left', sub: ad < 0.5,
                        alpha: alpha },
               z: -ad });
  }
  return out;
}
)NX2STYLE"},
    {"tiles",
     R"NX2STYLE({
  "name": "Tiles",
  "author": "nx2-flow",
  "description": "A row of square tiles over the selected game's own picture: in the manner of a well-known console's menu of 2013.",
  "endless": false,
  "navigation": {
    "type": "line"
  },
  "theme": "dark",
  "colors": {
    "background": "#0D1A30",
    "text": "#FFFFFF",
    "textDim": "#AEBBD0",
    "accent": "#FFFFFF",
    "onAccent": "#0D1A30",
    "surface": "#18294A",
    "surfaceHi": "#22375F",
    "badge": "#2C4472",
    "line": "#2C4472",
    "hintBar": "#0D1A30"
  },
  "background": [
    {
      "type": "gradient",
      "top": "#0C1A33",
      "bottom": "#1E3A6C",
      "from": 0,
      "to": 1
    },
    {
      "type": "selected",
      "alpha": 0.35,
      "y": 0.4,
      "fit": "cover",
      "images": "/nx2-flow/backgrounds",
      "fallback": "cover"
    },
    {
      "type": "gradient",
      "top": "#0C1A3300",
      "bottom": "#0C1A33",
      "from": 0.45,
      "to": 1
    },
    {
      "type": "waves",
      "color": "#7FB2FF30",
      "count": 3,
      "y": 0.72,
      "amplitude": 26,
      "wavelength": 700,
      "speed": 0.3,
      "thickness": 60
    },
    {
      "type": "glow",
      "color": "#4C8DFF",
      "x": 0.85,
      "y": 0.15,
      "radius": 420,
      "alpha": 0.25,
      "pulse": [
        0.6,
        1,
        6
      ]
    }
  ],
  "cover": {
    "reflection": false,
    "float": false,
    "case": false,
    "outline": "#FFFFFF"
  },
  "text": {
    "header": false,
    "host": false,
    "counter": false,
    "title": false,
    "subtitle": false,
    "clock": {
      "show": true,
      "x": 1150,
      "y": 50,
      "size": 22
    }
  },
  "buttons": {
    "pills": [
      {
        "action": "play",
        "label": "Start"
      },
      {
        "action": "flip",
        "label": "Flip"
      },
      {
        "action": "options",
        "label": "Options"
      },
      {
        "action": "shelf",
        "label": "Style"
      }
    ],
    "corners": true
  }
}
)NX2STYLE",
     R"NX2STYLE(// Tiles (nx2-flow's own style): A row of square tiles over the selected game's own picture: in the manner of a well-known console's menu of 2013.

// Tiles: a row near the top, the selected tile larger and first in line, its name under it.
function layout(ctx) {
  var out = [], small = 150, big = 216, gap = 18, x0 = 150 + big / 2, y = 250;
  for (var i = 0; i < ctx.count; i++) {
    var d = i - ctx.position, ad = Math.abs(d);
    if (d < -1.5 || d > 8) continue;
    var t = Math.min(ad, 1);
    var h = big + (small - big) * t;
    var x = d <= 0 ? x0 + d * (small + gap) : x0 + big / 2 + gap + small / 2 + (d - 1) * (small + gap) - (1 - t) * (big - small) / 2;
    if (d > 0 && d < 1) x = x0 + d * (big / 2 + gap + small / 2);
    out.push({ place: i, x: x, y: y - (h - small) / 2 + (big - small) / 2, h: h, aspect: 1, depth: 0.02, plain: true, art: 'icon',
               reflect: false, outline: ad < 0.5, shade: d < 0 ? 0.5 : 0,
               label: ad < 0.5 ? { dx: -h / 2, dy: h / 2 + 46, size: 30, align: 'left', sub: true } : undefined, z: -ad });
  }
  return out;
}
)NX2STYLE"},
    {"glass",
     R"NX2STYLE({
  "folders": true,
  "name": "Glass",
  "author": "nx2-flow",
  "description": "Five by three tiles with white glassy edges on a faint grid, a white top bar and a row of round buttons below: in the manner of a well-known console's menu of 2012.",
  "endless": false,
  "arrange": {
    "columns": 5,
    "rows": 3
  },
  "theme": "light",
  "colors": {
    "background": "#F3F4F6",
    "text": "#3E454C",
    "textDim": "#7C858E",
    "accent": "#1FB2EE",
    "surface": "#FFFFFF",
    "surfaceHi": "#FFFFFF",
    "badge": "#DCE1E6",
    "line": "#CCD3DA",
    "hintBar": "#E6EAEE"
  },
  "background": [
    {
      "type": "gradient",
      "top": "#FBFBFC",
      "bottom": "#E9ECEF",
      "from": 0,
      "to": 1
    },
    {
      "type": "grid",
      "color": "#E1E5E9",
      "size": 36,
      "line": 1,
      "scroll": [
        3,
        2
      ]
    },
    {
      "type": "glow",
      "color": "#FFFFFF",
      "x": 0.5,
      "y": 0.45,
      "radius": 560,
      "alpha": 0.35
    },
    {
      "type": "bubbles",
      "color": "#FFFFFF",
      "count": 8,
      "size": [
        24,
        70
      ],
      "speed": 10,
      "alpha": 0.35
    }
  ],
  "panels": [
    {
      "type": "box",
      "x": 0,
      "y": 0,
      "w": 1280,
      "h": 64,
      "radius": 0,
      "top": "#FFFFFF",
      "bottom": "#F1F3F5",
      "shadow": true
    },
    {
      "type": "box",
      "x": 0,
      "y": 612,
      "w": 1280,
      "h": 108,
      "radius": 0,
      "top": "#F4F6F8E6",
      "bottom": "#E4E8ECF2"
    }
  ],
  "cover": {
    "reflection": false,
    "float": false,
    "case": false,
    "outline": "#1FB2EE"
  },
  "text": {
    "header": false,
    "host": false,
    "counter": false,
    "battery": {
      "show": true,
      "x": 1180,
      "y": 20,
      "size": 16
    },
    "title": {
      "show": true,
      "y": 40,
      "size": 24
    },
    "subtitle": false,
    "folder": {
      "x": 84,
      "y": 10,
      "size": 22
    },
    "texts": [
      {
        "text": "{time}",
        "x": 1150,
        "y": 40,
        "size": 20,
        "color": "#7C858E",
        "align": "right"
      }
    ]
  },
  "buttons": {
    "pills": false,
    "corners": false,
    "items": [
      {
        "action": "views",
        "x": 44,
        "y": 32,
        "size": 46,
        "background": "#EEF1F4",
        "color": "#5E6770",
        "icon": "user",
        "ring": "#D1D7DD",
        "ringWidth": 2,
        "shadow": false
      },
      {
        "action": "options",
        "x": 276.0,
        "y": 664,
        "size": 62,
        "background": "#FFFFFF",
        "color": "#6C757E",
        "icon": "info",
        "ring": "#D4DAE0",
        "ringWidth": 2,
        "shadow": true
      },
      {
        "action": "start_settings",
        "x": 380.0,
        "y": 664,
        "size": 62,
        "background": "#FFFFFF",
        "color": "#6C757E",
        "icon": "check",
        "ring": "#D4DAE0",
        "ringWidth": 2,
        "shadow": true
      },
      {
        "action": "views",
        "x": 484.0,
        "y": 664,
        "size": 62,
        "background": "#FFFFFF",
        "color": "#6C757E",
        "icon": "search",
        "ring": "#D4DAE0",
        "ringWidth": 2,
        "shadow": true
      },
      {
        "action": "shelf",
        "x": 588.0,
        "y": 664,
        "size": 62,
        "background": "#FFFFFF",
        "color": "#6C757E",
        "icon": "shelf",
        "ring": "#D4DAE0",
        "ringWidth": 2,
        "shadow": true
      },
      {
        "action": "transfer",
        "x": 692.0,
        "y": 664,
        "size": 62,
        "background": "#FFFFFF",
        "color": "#6C757E",
        "icon": "link",
        "ring": "#D4DAE0",
        "ringWidth": 2,
        "shadow": true
      },
      {
        "action": "dump",
        "x": 796.0,
        "y": 664,
        "size": 62,
        "background": "#FFFFFF",
        "color": "#6C757E",
        "icon": "refresh",
        "ring": "#D4DAE0",
        "ringWidth": 2,
        "shadow": true
      },
      {
        "action": "settings",
        "x": 900.0,
        "y": 664,
        "size": 62,
        "background": "#FFFFFF",
        "color": "#6C757E",
        "icon": "gear",
        "ring": "#D4DAE0",
        "ringWidth": 2,
        "shadow": true
      },
      {
        "action": "exit",
        "x": 1004.0,
        "y": 664,
        "size": 62,
        "background": "#FFFFFF",
        "color": "#6C757E",
        "icon": "power",
        "ring": "#D4DAE0",
        "ringWidth": 2,
        "shadow": true
      },
      {
        "action": "page_prev",
        "x": 26,
        "y": 330,
        "size": 44,
        "background": "#FFFFFF00",
        "color": "#8C959E",
        "icon": "left",
        "shadow": false
      },
      {
        "action": "page_next",
        "x": 1254,
        "y": 330,
        "size": 44,
        "background": "#FFFFFF00",
        "color": "#8C959E",
        "icon": "right",
        "shadow": false
      }
    ]
  },
  "cursor": {
    "shape": "hand",
    "size": 64,
    "player": true,
    "playerText": "P1",
    "playerColor": "#1FB2EE"
  }
}
)NX2STYLE",
     R"NX2STYLE(// Glass (nx2-flow's own style): Five by three tiles with white glassy edges on a faint grid, a white top bar and a row of round buttons below: in the manner of a well-known console's menu of 2012.

// An arranged style's places (style.json's "arrange"): pages side by side, each a grid; a place's middle on the screen.
function placeOf(ctx, i, cellW, cellH, top) {
  var cols = ctx.pageColumns, pp = cols * ctx.pageRows;
  var page = Math.floor(i / pp), k = i % pp, r = Math.floor(k / cols), c = k % cols;
  var x = (ctx.screenWidth - cols * cellW) / 2 + cellW / 2 + c * cellW + (page - ctx.page) * ctx.screenWidth;
  return { x: x, y: top + cellH / 2 + r * cellH, page: page };
}
// A dot for each page under the grid, the page shown brighter.
function pageDots(ctx, out, y, color, colorOn) {
  var pp = ctx.pageColumns * ctx.pageRows, pages = Math.ceil(ctx.slots.length / pp), cur = Math.round(ctx.page);
  for (var p = 0; p < pages; p++) {
    var c = p === cur ? colorOn : color;
    out.push({ empty: true, place: -1, x: ctx.screenWidth / 2 + (p - (pages - 1) / 2) * 24, y: y, h: 8, aspect: 1,
               plate: { pad: 3, radius: 7, top: c, bottom: c }, z: 50 });
  }
}

// Glass: pages of five by three tiles, each the game's picture in a white glassy edge; empty places are faint glass.
// Hold A on a game to move it to another place (another page too: past the edge).
function layout(ctx) {
  var out = [];
  if (!ctx.slots) return out;
  var cellW = 196, cellH = 168, th = 132, top = 82;
  var edge = { pad: 6, radius: 22, top: '#FFFFFF', bottom: '#EEF2F5' };
  for (var i = 0; i < ctx.slots.length; i++) {
    var p = placeOf(ctx, i, cellW, cellH, top);
    if (p.x < -cellW || p.x > ctx.screenWidth + cellW) continue;
    var g = ctx.slots[i], sel = i === ctx.selectedSlot;
    if (g < 0) {
      out.push({ empty: true, place: -1, slot: i, x: p.x, y: p.y, h: th, aspect: 1,
                 plate: { pad: 6, radius: 22, top: '#FFFFFF70', bottom: '#FFFFFF38' }, outline: sel && ctx.carrying < 0, z: 0 });
      continue;
    }
    var grow = sel ? 1.07 : 1;
    out.push({ place: g, slot: i, x: p.x, y: p.y, h: th * grow, aspect: 1, depth: 0.03, plain: true, radius: 0.13, crop: true,
               art: 'icon', reflect: false, gloss: 0.55, outline: sel && ctx.carrying < 0, plate: edge, z: sel ? 10 : 0 });
  }
  if (ctx.carrying >= 0) {
    var q = placeOf(ctx, ctx.selectedSlot, cellW, cellH, top);
    out.push({ place: ctx.carrying, x: q.x, y: q.y - 12 + 4 * Math.sin(ctx.time * 5), h: th * 1.14, aspect: 1, depth: 0.03,
               plain: true, radius: 0.13, crop: true, art: 'icon', reflect: false, gloss: 0.55, outline: true, plate: edge, z: 100 });
  }
  pageDots(ctx, out, 596, '#B8C1CA', '#1FB2EE');
  return out;
}
)NX2STYLE"},
    {"pastel",
     R"NX2STYLE({
  "folders": true,
  "name": "Pastel",
  "author": "nx2-flow",
  "description": "Light tiles in white frames on pages, soft shapes drifting behind, the buttons down both sides and the time and battery in boxes of their own: a style that places its own buttons and boxes (style.json's panels and buttons.items).",
  "endless": false,
  "arrange": {
    "columns": 5,
    "rows": 3
  },
  "theme": "light",
  "colors": {
    "background": "#ECEEF8",
    "text": "#2F3340",
    "textDim": "#6D7286",
    "accent": "#2F7BF6",
    "surface": "#FFFFFF",
    "surfaceHi": "#FFFFFF",
    "badge": "#DADDEE",
    "line": "#CDD1E6",
    "hintBar": "#ECEEF8"
  },
  "background": [
    {
      "type": "gradient",
      "top": "#F1F2FA",
      "bottom": "#E2E5F4",
      "from": 0,
      "to": 1
    },
    {
      "type": "shapes",
      "color": "#FFFFFF",
      "count": 22,
      "size": [
        40,
        120
      ],
      "speed": 6,
      "alpha": 0.55
    }
  ],
  "cover": {
    "reflection": false,
    "float": false,
    "case": false,
    "outline": "#2F7BF6"
  },
  "text": {
    "header": false,
    "host": false,
    "counter": false,
    "title": false,
    "subtitle": false,
    "folder": {
      "x": 196,
      "y": 20,
      "size": 24,
      "background": "#FFFFFFD8"
    },
    "texts": [
      {
        "text": "{time}",
        "x": 99,
        "y": 47,
        "size": 26,
        "align": "center"
      },
      {
        "text": "{date}",
        "x": 99,
        "y": 67,
        "size": 13,
        "align": "center",
        "color": "#6D7286"
      },
      {
        "text": "{battery}",
        "x": 1181,
        "y": 66,
        "size": 15,
        "align": "center"
      },
      {
        "text": "{title}",
        "y": 662,
        "size": 24
      }
    ]
  },
  "panels": [
    {
      "x": 24,
      "y": 14,
      "w": 150,
      "h": 62,
      "radius": 16,
      "top": "#FFFFFFD8",
      "bottom": "#F4F5FBD8",
      "shadow": true
    },
    {
      "type": "battery",
      "x": 1106,
      "y": 14,
      "w": 150,
      "h": 62,
      "radius": 16,
      "top": "#FFFFFFD8",
      "bottom": "#F4F5FBD8",
      "shadow": true
    },
    {
      "x": 410,
      "y": 630,
      "w": 460,
      "h": 46,
      "radius": 23,
      "top": "#FFFFFFE0",
      "bottom": "#F4F5FBE0",
      "shadow": true
    }
  ],
  "buttons": {
    "pills": false,
    "corners": false,
    "sides": true,
    "items": [
      {
        "action": "style",
        "icon": "shelf",
        "x": 48,
        "y": 272,
        "size": 66,
        "shape": "rounded",
        "color": "#2F7BF6"
      },
      {
        "action": "options",
        "icon": "info",
        "x": 48,
        "y": 358,
        "size": 66,
        "shape": "rounded",
        "color": "#5A6072"
      },
      {
        "action": "settings",
        "icon": "gear",
        "x": 48,
        "y": 446,
        "size": 66,
        "shape": "rounded",
        "color": "#5A6072"
      },
      {
        "action": "transfer",
        "icon": "link",
        "x": 1232,
        "y": 272,
        "size": 66,
        "shape": "rounded",
        "color": "#E04A4A"
      },
      {
        "action": "exit",
        "icon": "power",
        "x": 1232,
        "y": 358,
        "size": 66,
        "shape": "rounded",
        "color": "#5A6072"
      },
      {
        "action": "start_settings",
        "icon": "check",
        "x": 1232,
        "y": 446,
        "size": 66,
        "shape": "rounded",
        "color": "#2FA84F"
      }
    ]
  },
  "cursor": {
    "shape": "hand",
    "size": 64,
    "player": true,
    "playerText": "P1",
    "playerColor": "#2F7BF6"
  }
}
)NX2STYLE",
     R"NX2STYLE(// Pastel (nx2-flow's own style): Light tiles in white frames on pages, soft shapes drifting behind, the buttons down both sides and the time and battery in boxes of their own: a style that places its own buttons and boxes (style.json's panels and buttons.items).

// An arranged style's places (style.json's "arrange"): pages side by side, each a grid; a place's middle on the screen.
function placeOf(ctx, i, cellW, cellH, top) {
  var cols = ctx.pageColumns, pp = cols * ctx.pageRows;
  var page = Math.floor(i / pp), k = i % pp, r = Math.floor(k / cols), c = k % cols;
  var x = (ctx.screenWidth - cols * cellW) / 2 + cellW / 2 + c * cellW + (page - ctx.page) * ctx.screenWidth;
  return { x: x, y: top + cellH / 2 + r * cellH, page: page };
}
// A dot for each page under the grid, the page shown brighter.
function pageDots(ctx, out, y, color, colorOn) {
  var pp = ctx.pageColumns * ctx.pageRows, pages = Math.ceil(ctx.slots.length / pp), cur = Math.round(ctx.page);
  for (var p = 0; p < pages; p++) {
    var c = p === cur ? colorOn : color;
    out.push({ empty: true, place: -1, x: ctx.screenWidth / 2 + (p - (pages - 1) / 2) * 24, y: y, h: 8, aspect: 1,
               plate: { pad: 3, radius: 7, top: c, bottom: c }, z: 50 });
  }
}

// Pastel: pages of five by three tiles in white frames; empty places stay as faint frames; dots for the pages.
function layout(ctx) {
  var out = [];
  if (!ctx.slots) return out;
  var cellW = 170, cellH = 166, th = 134, top = 112;
  var frame = { pad: 8, radius: 28, top: '#FFFFFF', bottom: '#F2F3FA' };
  for (var i = 0; i < ctx.slots.length; i++) {
    var p = placeOf(ctx, i, cellW, cellH, top);
    if (p.x < -cellW || p.x > ctx.screenWidth + cellW) continue;
    var g = ctx.slots[i], sel = i === ctx.selectedSlot;
    if (g < 0) {
      out.push({ empty: true, place: -1, slot: i, x: p.x, y: p.y, h: th, aspect: 1,
                 plate: { pad: 8, radius: 28, top: '#FFFFFF70', bottom: '#FFFFFF40' }, outline: sel && ctx.carrying < 0, z: 0 });
      continue;
    }
    out.push({ place: g, slot: i, x: p.x, y: p.y, h: th, aspect: 1, depth: 0, plain: true, radius: 0.16, art: 'icon', reflect: false,
               outline: sel && ctx.carrying < 0, plate: frame, z: sel ? 10 : 0 });
  }
  if (ctx.carrying >= 0) {
    var q = placeOf(ctx, ctx.selectedSlot, cellW, cellH, top);
    out.push({ place: ctx.carrying, x: q.x, y: q.y - 10 + 4 * Math.sin(ctx.time * 5), h: th * 1.12, aspect: 1, depth: 0,
               plain: true, radius: 0.16, art: 'icon', reflect: false, outline: true, plate: frame, z: 100 });
  }
  pageDots(ctx, out, 698, '#C3C7DD', '#2FA84F');
  return out;
}
)NX2STYLE"},
    {"home",
     R"NX2STYLE({
  "name": "Home",
  "author": "nx2-flow",
  "description": "A row of square tiles, a ring round the chosen one and its name over it, round buttons under them, the time and the battery at the top: in the manner of this console's own HOME menu.",
  "endless": false,
  "navigation": {
    "type": "line"
  },
  "colors": {
    "accent": "#00C3E3"
  },
  "cover": {
    "reflection": false,
    "float": false,
    "case": false,
    "outline": "#00C3E3"
  },
  "text": {
    "header": false,
    "host": false,
    "counter": false,
    "title": false,
    "subtitle": false,
    "clock": {
      "show": true,
      "x": 1040,
      "y": 48,
      "size": 24
    },
    "battery": {
      "show": true,
      "x": 1124,
      "y": 47,
      "size": 20
    }
  },
  "buttons": {
    "pills": false,
    "corners": false,
    "startHint": true,
    "row": {
      "y": 560,
      "gap": 104,
      "items": [
        "options",
        "transfer",
        "style",
        "start_settings",
        "settings",
        "exit"
      ]
    }
  }
}
)NX2STYLE",
     R"NX2STYLE(// Home (nx2-flow's own style): A row of square tiles, a ring round the chosen one and its name over it, round buttons under them, the time and the battery at the top: in the manner of this console's own HOME menu.

// Home: one row of square tiles from the left, the row moving on once the chosen one is near its right end; the chosen one
// ringed, its name over it in the accent's colour.
function layout(ctx) {
  var out = [], tile = 176, gap = 12, left = 92, y = 318, shown = 6;
  var scroll = Math.max(0, Math.min(ctx.position - (shown - 2), ctx.count - shown));
  for (var i = 0; i < ctx.count; i++) {
    var x = left + tile / 2 + (i - scroll) * (tile + gap);
    if (x < -tile || x > ctx.screenWidth + tile) continue;
    var sel = i === ctx.selected;
    out.push({ place: i, x: x, y: y, h: tile, aspect: 1, depth: 0.01, plain: true, radius: 0.0, art: 'icon', reflect: false,
               outline: sel, z: sel ? 1 : 0,
               label: sel ? { dx: -tile / 2, dy: -tile / 2 - 22, size: 24, align: 'left', accent: true } : undefined });
  }
  return out;
}
)NX2STYLE"},
    {"list",
     R"NX2STYLE({
  "name": "List",
  "author": "nx2-flow",
  "description": "One game a line: its icon, its name, its maker and version.",
  "endless": false,
  "navigation": {
    "type": "vertical"
  },
  "theme": "dark",
  "cover": {
    "reflection": false,
    "float": false,
    "case": false
  },
  "background": [
    {
      "type": "gradient",
      "top": "#1A1C20",
      "bottom": "#24272D",
      "from": 0,
      "to": 1
    }
  ],
  "text": {
    "header": true,
    "host": true,
    "counter": true,
    "title": false,
    "subtitle": false
  }
}
)NX2STYLE",
     R"NX2STYLE(// List (nx2-flow's own style): One game a line: its icon, its name, its maker and version.

// List: a line a game, scrolling to keep the selected one in the middle.
function layout(ctx) {
  var out = [], x = 220, h = 64, step = 80, mid = 300;
  for (var i = 0; i < ctx.count; i++) {
    var d = i - ctx.position;
    var y = mid + d * step;
    if (y < 70 || y > 560) continue;
    var sel = Math.abs(d) < 0.5;
    out.push({ place: i, x: x, y: y, h: sel ? h * 1.12 : h, aspect: 1, depth: 0.02, plain: true, art: 'icon', reflect: false,
               outline: sel, shade: sel ? 0 : 0.25,
               label: { dx: h / 2 + 24, dy: -2, size: 22, align: 'left', sub: true, alpha: sel ? 1 : 0.75 }, z: sel ? 1 : 0 });
  }
  return out;
}
)NX2STYLE"},
    {"grid",
     R"NX2STYLE({
  "folders": true,
  "name": "Grid",
  "author": "nx2-flow",
  "description": "The covers in rows, six across.",
  "endless": false,
  "navigation": {
    "type": "grid",
    "columns": 6
  },
  "cover": {
    "reflection": false,
    "float": false,
    "case": true
  },
  "text": {
    "header": true,
    "host": true,
    "counter": true
  }
}
)NX2STYLE",
     R"NX2STYLE(// Grid (nx2-flow's own style): The covers in rows, six across.

// The row a grid shows first: the selected game's row kept in sight, the rows moving smoothly as it changes.
function firstRow(ctx, rows) {
  var lastRow = Math.floor((ctx.count - 1) / ctx.columns);
  var row = ctx.position / ctx.columns;
  return Math.max(0, Math.min(row - Math.floor(rows / 2), Math.max(0, lastRow - rows + 1)));
}

// Grid: six cases across, two rows in sight.
function layout(ctx) {
  var cols = ctx.columns, rows = 2, out = [];
  var ch = 220, cw = ch * 0.615, gx = 40, gy = 34;
  var gridW = cols * cw + (cols - 1) * gx;
  var x0 = (ctx.screenWidth - gridW) / 2 + cw / 2, y0 = 84 + ch / 2;
  var first = firstRow(ctx, rows);
  for (var i = 0; i < ctx.count; i++) {
    var row = Math.floor(i / cols), col = i % cols;
    var y = y0 + (row - first) * (ch + gy);
    if (y < -ch || y > ctx.screenHeight * 0.80) continue;
    var sel = i === ctx.selected;
    out.push({ place: i, x: x0 + col * (cw + gx), y: y, h: ch * (sel ? 1.06 : 1), yaw: sel ? 0.12 * Math.sin(ctx.time * 1.5) : 0,
               reflect: false, outline: sel, shade: sel ? 0 : 0.12, z: sel ? 10 : 0 });
  }
  return out;
}
)NX2STYLE"},
    {"cards",
     R"NX2STYLE({
  "folders": true,
  "name": "Cards",
  "author": "nx2-flow",
  "description": "A grid of cards, three across: each game's icon, its name, maker, version, size, what it is and its saved data.",
  "endless": false,
  "navigation": {
    "type": "grid",
    "columns": 3
  },
  "theme": "dark",
  "colors": {
    "background": "#16181D",
    "text": "#F2F4F8",
    "textDim": "#9AA3B2",
    "accent": "#4FD1C5",
    "onAccent": "#10221F",
    "surface": "#22262E",
    "surfaceHi": "#2C313B",
    "badge": "#3A404C",
    "line": "#343A45",
    "hintBar": "#16181D"
  },
  "background": [
    {
      "type": "gradient",
      "top": "#1B1E25",
      "bottom": "#111317",
      "from": 0,
      "to": 1
    },
    {
      "type": "glow",
      "color": "#4FD1C5",
      "x": 0.1,
      "y": 0.0,
      "radius": 520,
      "alpha": 0.1
    }
  ],
  "cover": {
    "reflection": false,
    "float": false,
    "case": false,
    "outline": "#4FD1C5"
  },
  "text": {
    "header": true,
    "host": false,
    "counter": true,
    "title": false,
    "subtitle": false
  }
}
)NX2STYLE",
     R"NX2STYLE(// Cards (nx2-flow's own style): A grid of cards, three across: each game's icon, its name, maker, version, size, what it is and its saved data.

// The row a grid shows first: the selected game's row kept in sight, the rows moving smoothly as it changes.
function firstRow(ctx, rows) {
  var lastRow = Math.floor((ctx.count - 1) / ctx.columns);
  var row = ctx.position / ctx.columns;
  return Math.max(0, Math.min(row - Math.floor(rows / 2), Math.max(0, lastRow - rows + 1)));
}

// Cards: three across, three rows in sight; a card a game: its icon on the left, its facts beside it.
function layout(ctx) {
  var cols = ctx.columns, rows = 3, out = [];
  var cw = 376, chh = 150, gx = 22, gy = 20, icon = 112, top = 82;
  var x0 = (ctx.screenWidth - (cols * cw + (cols - 1) * gx)) / 2 + cw / 2;
  var first = firstRow(ctx, rows);
  for (var i = 0; i < ctx.count; i++) {
    var row = Math.floor(i / cols), col = i % cols;
    var x = x0 + col * (cw + gx), y = top + chh / 2 + (row - first) * (chh + gy);
    if (y < -chh || y > 600) continue;
    var sel = i === ctx.selected;
    var panel = sel ? { pad: 1, radius: 18, top: '#323844', bottom: '#2A2F39' } : { pad: 1, radius: 18, top: '#252A33', bottom: '#1F232B' };
    out.push({ empty: true, place: i, x: x, y: y, h: chh, aspect: cw / chh, plate: panel, outline: sel, z: sel ? 10 : 0,
               label: { dx: -cw / 2 + icon + 40, dy: -chh / 2 + 42, size: 21, align: 'left', width: cw - icon - 60,
                        fields: ['line', 'kind', 'slot'], lineSize: 15 } });
    out.push({ place: i, x: x - cw / 2 + 18 + icon / 2, y: y, h: icon, aspect: 1, depth: 0, plain: true, radius: 0.12,
               art: 'icon', reflect: false, z: sel ? 11 : 1 });
  }
  return out;
}
)NX2STYLE"},
    {"details",
     R"NX2STYLE({
  "name": "Details",
  "author": "nx2-flow",
  "description": "A list of wide rows: each game's icon, name and maker on the left, what it is, its size and saved data on the right.",
  "endless": false,
  "navigation": {
    "type": "vertical"
  },
  "theme": "dark",
  "colors": {
    "background": "#16181D",
    "text": "#F2F4F8",
    "textDim": "#9AA3B2",
    "accent": "#4FD1C5",
    "onAccent": "#10221F",
    "surface": "#22262E",
    "surfaceHi": "#2C313B",
    "badge": "#3A404C",
    "line": "#343A45",
    "hintBar": "#16181D"
  },
  "background": [
    {
      "type": "gradient",
      "top": "#1B1E25",
      "bottom": "#111317",
      "from": 0,
      "to": 1
    }
  ],
  "cover": {
    "reflection": false,
    "float": false,
    "case": false,
    "outline": "#4FD1C5"
  },
  "text": {
    "header": true,
    "host": true,
    "counter": true,
    "title": false,
    "subtitle": false
  }
}
)NX2STYLE",
     R"NX2STYLE(// Details (nx2-flow's own style): A list of wide rows: each game's icon, name and maker on the left, what it is, its size and saved data on the right.

// Details: a row a game across the screen, six in sight, the chosen one lit and ringed.
function layout(ctx) {
  var out = [], rw = 1120, rh = 74, step = 84, icon = 58, top = 96;
  var first = Math.max(0, Math.min(ctx.position - 2.5, ctx.count - 6));
  var cx = ctx.screenWidth / 2;
  for (var i = 0; i < ctx.count; i++) {
    var y = top + rh / 2 + (i - first) * step;
    if (y < 60 || y > 600) continue;
    var sel = i === ctx.selected;
    var panel = sel ? { pad: 1, radius: 14, top: '#323844', bottom: '#2A2F39' } : { pad: 1, radius: 14, top: '#20242C', bottom: '#1C2027' };
    out.push({ empty: true, place: i, x: cx, y: y, h: rh, aspect: rw / rh, plate: panel, outline: sel, z: sel ? 10 : 0,
               label: { dx: -rw / 2 + icon + 44, dy: -4, size: 21, align: 'left', width: 560, fields: ['publisher'], lineSize: 15 } });
    out.push({ place: i, x: cx - rw / 2 + 16 + icon / 2, y: y, h: icon, aspect: 1, depth: 0, plain: true, radius: 0.12,
               art: 'icon', reflect: false, z: sel ? 11 : 1 });
    // (the facts on the right, a column of their own)
    out.push({ empty: true, place: i, x: cx + rw / 2 - 26, y: y, h: 1, aspect: 1, z: 12,
               label: { dx: 0, dy: -14, size: 15, align: 'right', title: false, width: 420, fields: ['kind', 'line', 'slot'],
                        lineSize: 14 } });
  }
  return out;
}
)NX2STYLE"},
    {"showcase",
     R"NX2STYLE({
  "name": "Showcase",
  "author": "nx2-flow",
  "description": "The chosen game large on the left, everything known of it on the right, the rest in a strip below.",
  "endless": false,
  "navigation": {
    "type": "line"
  },
  "theme": "dark",
  "colors": {
    "background": "#16181D",
    "text": "#F2F4F8",
    "textDim": "#9AA3B2",
    "accent": "#4FD1C5",
    "onAccent": "#10221F",
    "surface": "#22262E",
    "surfaceHi": "#2C313B",
    "badge": "#3A404C",
    "line": "#343A45",
    "hintBar": "#16181D"
  },
  "background": [
    {
      "type": "gradient",
      "top": "#1B1E25",
      "bottom": "#0E1014",
      "from": 0,
      "to": 1
    },
    {
      "type": "selected",
      "alpha": 0.22,
      "fit": "cover",
      "images": "/nx2-flow/backgrounds",
      "fallback": "cover"
    },
    {
      "type": "gradient",
      "top": "#16181DB0",
      "bottom": "#16181D",
      "from": 0,
      "to": 1
    }
  ],
  "cover": {
    "reflection": true,
    "float": true,
    "case": true,
    "outline": "#4FD1C5"
  },
  "text": {
    "header": true,
    "host": false,
    "counter": true,
    "title": false,
    "subtitle": false
  }
}
)NX2STYLE",
     R"NX2STYLE(// Showcase (nx2-flow's own style): The chosen game large on the left, everything known of it on the right, the rest in a strip below.

// Showcase: the chosen game as a case, turning a little, its facts beside it; a strip of every game's icon below.
function layout(ctx) {
  var out = [], sel = ctx.selected;
  if (sel >= 0 && sel < ctx.count) {
    out.push({ place: sel, x: 300, y: 300, h: 360, yaw: 0.22 * Math.sin(ctx.time * 0.6), z: 10, reflect: false });
    out.push({ empty: true, place: sel, x: 560, y: 150, h: 1, aspect: 1, z: 11,
               label: { dx: 0, dy: 0, size: 34, align: 'left', width: 640,
                        fields: ['publisher', 'version', 'size', 'kind', 'id', 'slot', 'start', 'error'], lineSize: 19 } });
  }
  var strip = 64, gap = 12, y = 560;
  var first = Math.max(0, Math.min(ctx.position - 7, ctx.count - 16));
  for (var i = 0; i < ctx.count; i++) {
    var x = 64 + strip / 2 + (i - first) * (strip + gap);
    if (x < -strip || x > ctx.screenWidth + strip) continue;
    var on = i === sel;
    out.push({ place: i, x: x, y: y - (on ? 6 : 0), h: on ? strip * 1.15 : strip, aspect: 1, depth: 0, plain: true, radius: 0.14,
               art: 'icon', reflect: false, shade: on ? 0 : 0.35, outline: on, z: on ? 21 : 20 });
  }
  return out;
}
)NX2STYLE"},
    {"cartridges",
     R"NX2STYLE({
  "name": "Cartridges",
  "author": "nx2-flow",
  "description": "Grey cartridges on black, a blinking PUSH START and big pixels: the home menu an 8-bit console of 1985 might have had.",
  "endless": false,
  "navigation": {
    "type": "grid",
    "columns": 5
  },
  "theme": "dark",
  "colors": {
    "background": "#000000",
    "text": "#FCFCFC",
    "textDim": "#BCBCBC",
    "accent": "#E40058",
    "onAccent": "#FCFCFC",
    "surface": "#1C1C1C",
    "surfaceHi": "#2C2C2C",
    "badge": "#3C3C3C",
    "line": "#3C3C3C",
    "hintBar": "#000000"
  },
  "background": [
    {
      "type": "gradient",
      "top": "#000000",
      "bottom": "#0C0C24",
      "from": 0,
      "to": 1
    },
    {
      "type": "particles",
      "color": "#FCFCFC",
      "count": 30,
      "size": [
        1,
        2
      ],
      "speed": 0,
      "alpha": 0.5
    },
    {
      "type": "scanlines",
      "color": "#00000060",
      "size": [
        3,
        3
      ]
    }
  ],
  "cover": {
    "reflection": false,
    "float": false,
    "case": false,
    "outline": "#E40058",
    "pixelate": 6
  },
  "models": {
    "nes": {
      "parts": [
        {
          "box": [
            0,
            -0.075,
            0,
            0.87,
            0.79,
            0.13
          ],
          "color": "#7C7C7C"
        },
        {
          "box": [
            -0.2825,
            0.405,
            0,
            0.305,
            0.17,
            0.13
          ],
          "color": "#7C7C7C"
        },
        {
          "box": [
            0.1525,
            0.39,
            0,
            0.565,
            0.14,
            0.13
          ],
          "color": "#7C7C7C"
        },
        {
          "box": [
            0,
            -0.485,
            0,
            0.8,
            0.03,
            0.12
          ],
          "color": "#7C7C7C"
        },
        {
          "box": [
            0.4225,
            0.42,
            0,
            0.025,
            0.08,
            0.1
          ],
          "color": "#4C4C4C"
        },
        {
          "box": [
            -0.095,
            -0.07,
            -0.067,
            0.012,
            0.8,
            0.004
          ],
          "color": "#626262"
        },
        {
          "box": [
            -0.22,
            -0.445,
            -0.066,
            0.25,
            0.014,
            0.004
          ],
          "color": "#4C4C4C"
        },
        {
          "box": [
            -0.22,
            -0.413,
            -0.066,
            0.25,
            0.014,
            0.004
          ],
          "color": "#4C4C4C"
        },
        {
          "box": [
            -0.22,
            -0.381,
            -0.066,
            0.25,
            0.014,
            0.004
          ],
          "color": "#4C4C4C"
        },
        {
          "box": [
            -0.22,
            -0.349,
            -0.066,
            0.25,
            0.014,
            0.004
          ],
          "color": "#4C4C4C"
        },
        {
          "box": [
            -0.215,
            -0.31,
            -0.069,
            0.24,
            0.022,
            0.008
          ],
          "color": "#626262"
        },
        {
          "box": [
            -0.215,
            -0.27,
            -0.069,
            0.24,
            0.022,
            0.008
          ],
          "color": "#626262"
        },
        {
          "box": [
            -0.215,
            -0.23,
            -0.069,
            0.24,
            0.022,
            0.008
          ],
          "color": "#626262"
        },
        {
          "box": [
            -0.215,
            -0.19,
            -0.069,
            0.24,
            0.022,
            0.008
          ],
          "color": "#626262"
        },
        {
          "box": [
            -0.215,
            -0.15,
            -0.069,
            0.24,
            0.022,
            0.008
          ],
          "color": "#626262"
        },
        {
          "box": [
            -0.215,
            -0.11,
            -0.069,
            0.24,
            0.022,
            0.008
          ],
          "color": "#626262"
        },
        {
          "box": [
            -0.215,
            -0.07,
            -0.069,
            0.24,
            0.022,
            0.008
          ],
          "color": "#626262"
        },
        {
          "box": [
            -0.215,
            -0.03,
            -0.069,
            0.24,
            0.022,
            0.008
          ],
          "color": "#626262"
        },
        {
          "box": [
            -0.215,
            0.01,
            -0.069,
            0.24,
            0.022,
            0.008
          ],
          "color": "#626262"
        },
        {
          "box": [
            -0.215,
            0.05,
            -0.069,
            0.24,
            0.022,
            0.008
          ],
          "color": "#626262"
        },
        {
          "box": [
            -0.215,
            0.09,
            -0.069,
            0.24,
            0.022,
            0.008
          ],
          "color": "#626262"
        },
        {
          "box": [
            -0.215,
            0.13,
            -0.069,
            0.24,
            0.022,
            0.008
          ],
          "color": "#626262"
        },
        {
          "box": [
            -0.215,
            0.17,
            -0.069,
            0.24,
            0.022,
            0.008
          ],
          "color": "#626262"
        },
        {
          "box": [
            -0.215,
            0.21,
            -0.069,
            0.24,
            0.022,
            0.008
          ],
          "color": "#626262"
        },
        {
          "box": [
            -0.215,
            0.25,
            -0.069,
            0.24,
            0.022,
            0.008
          ],
          "color": "#626262"
        },
        {
          "box": [
            -0.215,
            0.29,
            -0.069,
            0.24,
            0.022,
            0.008
          ],
          "color": "#626262"
        },
        {
          "box": [
            -0.215,
            0.33,
            -0.069,
            0.24,
            0.022,
            0.008
          ],
          "color": "#626262"
        },
        {
          "box": [
            -0.215,
            0.37,
            -0.069,
            0.24,
            0.022,
            0.008
          ],
          "color": "#626262"
        },
        {
          "box": [
            -0.215,
            0.46,
            -0.07,
            0.24,
            0.05,
            0.01
          ],
          "color": "#7C7C7C"
        },
        {
          "box": [
            0.18,
            -0.115,
            -0.068,
            0.47,
            0.69,
            0.004
          ],
          "color": "#2A2A2A"
        },
        {
          "box": [
            0.18,
            -0.115,
            -0.071,
            0.43,
            0.65,
            0.004
          ],
          "color": "#F0F0F0",
          "label": "front"
        },
        {
          "box": [
            0.06,
            0.305,
            -0.069,
            0.1,
            0.016,
            0.006
          ],
          "color": "#4C4C4C"
        },
        {
          "box": [
            0.06,
            0.321,
            -0.069,
            0.07,
            0.016,
            0.006
          ],
          "color": "#4C4C4C"
        },
        {
          "box": [
            0.06,
            0.337,
            -0.069,
            0.045,
            0.016,
            0.006
          ],
          "color": "#4C4C4C"
        },
        {
          "box": [
            0.06,
            0.353,
            -0.069,
            0.02,
            0.016,
            0.006
          ],
          "color": "#4C4C4C"
        }
      ],
      "labelColor": "#202020"
    }
  },
  "text": {
    "font": "pixel",
    "pixel": 3,
    "header": false,
    "host": false,
    "counter": false,
    "title": {
      "show": true,
      "y": -118,
      "size": 30
    },
    "subtitle": false,
    "texts": [
      {
        "text": "SELECT A GAME",
        "y": 66,
        "size": 30,
        "color": "#FCFCFC"
      },
      {
        "text": "PUSH START",
        "y": 640,
        "size": 24,
        "color": "#E40058",
        "blink": 1.2
      }
    ]
  },
  "buttons": {
    "pills": false,
    "corners": true
  }
}
)NX2STYLE",
     R"NX2STYLE(// Cartridges (nx2-flow's own style): Grey cartridges on black, a blinking PUSH START and big pixels: the home menu an 8-bit console of 1985 might have had.

// The row a grid shows first: the selected game's row kept in sight, the rows moving smoothly as it changes.
function firstRow(ctx, rows) {
  var lastRow = Math.floor((ctx.count - 1) / ctx.columns);
  var row = ctx.position / ctx.columns;
  return Math.max(0, Math.min(row - Math.floor(rows / 2), Math.max(0, lastRow - rows + 1)));
}

// Cartridges: five across, three rows; each game a grey cartridge (the style's own model, "nes" in style.json) with its
// picture on the label; the chosen one hops and turns a little.
function layout(ctx) {
  var cols = ctx.columns, rows = 3, out = [];
  var cw = 200, ch = 158, tall = 132, top = 96;
  var x0 = (ctx.screenWidth - cols * cw) / 2 + cw / 2;
  var first = firstRow(ctx, rows);
  for (var i = 0; i < ctx.count; i++) {
    var row = Math.floor(i / cols), col = i % cols;
    var y = top + ch / 2 + (row - first) * ch;
    if (y < -ch || y > ctx.screenHeight * 0.80) continue;
    var sel = i === ctx.selected;
    var hop = sel ? Math.abs(Math.sin(ctx.time * 6)) * 6 : 0;
    out.push({ place: i, x: x0 + col * cw, y: y - hop, h: tall * (sel ? 1.06 : 1), model: 'nes', aspect: 0.87, outline: sel,
               art: 'icon', reflect: false,
               yaw: sel ? 0.25 * Math.sin(ctx.time * 1.5) : 0.08, pitch: -0.08, z: sel ? 10 : 0 });
  }
  return out;
}
)NX2STYLE"},
    {"pixel-list",
     R"NX2STYLE({
  "name": "Pixel List",
  "author": "nx2-flow",
  "description": "A list in big white letters on blue, as a game's own menu of 1987 was: the home menu an 8-bit console might have had.",
  "endless": false,
  "navigation": {
    "type": "vertical"
  },
  "theme": "dark",
  "colors": {
    "background": "#0828A8",
    "text": "#FCFCFC",
    "textDim": "#A4B4FC",
    "accent": "#FCE4A0",
    "onAccent": "#0828A8",
    "surface": "#0C34C8",
    "surfaceHi": "#1844E0",
    "badge": "#2050F0",
    "line": "#3C5CF0",
    "hintBar": "#0828A8"
  },
  "background": [
    {
      "type": "gradient",
      "top": "#0828A8",
      "bottom": "#0828A8",
      "from": 0,
      "to": 1
    },
    {
      "type": "scanlines",
      "color": "#00000040",
      "size": [
        3,
        3
      ]
    }
  ],
  "cover": {
    "reflection": false,
    "float": false,
    "case": false,
    "outline": "#FCE4A0",
    "pixelate": 8
  },
  "text": {
    "font": "pixel",
    "pixel": 3,
    "header": false,
    "host": false,
    "counter": true,
    "title": false,
    "subtitle": false,
    "texts": [
      {
        "text": "- GAME SELECT -",
        "y": 70,
        "size": 30,
        "color": "#FCE4A0"
      }
    ]
  },
  "buttons": {
    "pills": [
      {
        "action": "play",
        "label": "START"
      },
      {
        "action": "options",
        "label": "OPTIONS"
      },
      {
        "action": "shelf",
        "label": "STYLE"
      }
    ],
    "corners": false
  }
}
)NX2STYLE",
     R"NX2STYLE(// Pixel List (nx2-flow's own style): A list in big white letters on blue, as a game's own menu of 1987 was: the home menu an 8-bit console might have had.

// Pixel List: a line a game, the chosen one in the accent's colour and ringed, six lines in sight.
function layout(ctx) {
  var out = [], x = 300, h = 48, step = 66, mid = 320;
  var first = Math.max(0, Math.min(ctx.position - 2.5, ctx.count - 6));
  for (var i = 0; i < ctx.count; i++) {
    var y = mid - 2.5 * step + (i - first) * step;
    if (y < 100 || y > 600) continue;
    var sel = i === ctx.selected;
    out.push({ place: i, x: x, y: y, h: h, aspect: 1, depth: 0, plain: true, radius: 0, art: 'icon', reflect: false,
               outline: sel, z: sel ? 1 : 0,
               label: { dx: h / 2 + 28, dy: 12, size: 27, align: 'left', accent: sel } });
  }
  return out;
}
)NX2STYLE"},
    {"super",
     R"NX2STYLE({
  "name": "Super",
  "author": "nx2-flow",
  "description": "Wide grey cartridges in a row over a moving lavender check, purple words in pixels: the home menu a 16-bit console of 1990 might have had.",
  "endless": true,
  "navigation": {
    "type": "line"
  },
  "theme": "light",
  "colors": {
    "background": "#E8E4F4",
    "text": "#3A2470",
    "textDim": "#6E5AA8",
    "accent": "#7B4FD0",
    "onAccent": "#FFFFFF",
    "surface": "#F4F2FA",
    "surfaceHi": "#FFFFFF",
    "badge": "#D4CCEC",
    "line": "#C4BAE4",
    "hintBar": "#E8E4F4"
  },
  "background": [
    {
      "type": "checker",
      "color": "#CFC8EC",
      "top": "#DCD6F2",
      "size": [
        40,
        40
      ],
      "scroll": [
        18,
        12
      ]
    },
    {
      "type": "gradient",
      "top": "#FFFFFF00",
      "bottom": "#B8AEE0",
      "from": 0.55,
      "to": 1
    }
  ],
  "cover": {
    "reflection": false,
    "float": false,
    "case": false,
    "outline": "#7B4FD0",
    "pixelate": 4
  },
  "models": {
    "snes": {
      "parts": [
        {
          "box": [
            0,
            0,
            0,
            0.96,
            1.0,
            0.2
          ],
          "color": "#B9B9C1"
        },
        {
          "box": [
            -0.595,
            0.04,
            0.02,
            0.23,
            0.92,
            0.16
          ],
          "color": "#AEAEB7"
        },
        {
          "box": [
            0.595,
            0.04,
            0.02,
            0.23,
            0.92,
            0.16
          ],
          "color": "#AEAEB7"
        },
        {
          "box": [
            0,
            -0.27,
            -0.102,
            0.88,
            0.42,
            0.004
          ],
          "color": "#1E1E22"
        },
        {
          "box": [
            0.0,
            -0.27,
            -0.105,
            0.84,
            0.38,
            0.004
          ],
          "color": "#F4F4F4",
          "label": "front"
        },
        {
          "box": [
            0,
            0.255,
            -0.096,
            0.8,
            0.38,
            0.004
          ],
          "color": "#8E8E98"
        },
        {
          "box": [
            0,
            0.27,
            -0.098,
            0.76,
            0.32,
            0.004
          ],
          "color": "#B9B9C1"
        },
        {
          "box": [
            -0.133,
            0.27,
            -0.099,
            0.01,
            0.32,
            0.004
          ],
          "color": "#8E8E98"
        },
        {
          "box": [
            0.133,
            0.27,
            -0.099,
            0.01,
            0.32,
            0.004
          ],
          "color": "#8E8E98"
        },
        {
          "box": [
            -0.595,
            -0.29,
            -0.061,
            0.23,
            0.012,
            0.004
          ],
          "color": "#8E8E98"
        },
        {
          "box": [
            -0.595,
            -0.12,
            -0.061,
            0.23,
            0.012,
            0.004
          ],
          "color": "#8E8E98"
        },
        {
          "box": [
            -0.595,
            0.05,
            -0.061,
            0.23,
            0.012,
            0.004
          ],
          "color": "#8E8E98"
        },
        {
          "box": [
            -0.595,
            0.22,
            -0.061,
            0.23,
            0.012,
            0.004
          ],
          "color": "#8E8E98"
        },
        {
          "box": [
            -0.595,
            0.38,
            -0.061,
            0.23,
            0.012,
            0.004
          ],
          "color": "#8E8E98"
        },
        {
          "box": [
            -0.64,
            0.43,
            -0.062,
            0.035,
            0.035,
            0.004
          ],
          "color": "#62626C"
        },
        {
          "box": [
            -0.64,
            0.43,
            -0.064,
            0.016,
            0.016,
            0.004
          ],
          "color": "#C8C8A0"
        },
        {
          "box": [
            0.595,
            -0.29,
            -0.061,
            0.23,
            0.012,
            0.004
          ],
          "color": "#8E8E98"
        },
        {
          "box": [
            0.595,
            -0.12,
            -0.061,
            0.23,
            0.012,
            0.004
          ],
          "color": "#8E8E98"
        },
        {
          "box": [
            0.595,
            0.05,
            -0.061,
            0.23,
            0.012,
            0.004
          ],
          "color": "#8E8E98"
        },
        {
          "box": [
            0.595,
            0.22,
            -0.061,
            0.23,
            0.012,
            0.004
          ],
          "color": "#8E8E98"
        },
        {
          "box": [
            0.595,
            0.38,
            -0.061,
            0.23,
            0.012,
            0.004
          ],
          "color": "#8E8E98"
        },
        {
          "box": [
            0.64,
            0.43,
            -0.062,
            0.035,
            0.035,
            0.004
          ],
          "color": "#62626C"
        },
        {
          "box": [
            0.64,
            0.43,
            -0.064,
            0.016,
            0.016,
            0.004
          ],
          "color": "#C8C8A0"
        },
        {
          "box": [
            0,
            0.505,
            0,
            0.8,
            0.012,
            0.14
          ],
          "color": "#62626C"
        }
      ],
      "labelColor": "#202024"
    }
  },
  "text": {
    "font": "pixel",
    "pixel": 2,
    "header": false,
    "host": false,
    "counter": false,
    "title": {
      "show": true,
      "y": -124,
      "size": 30
    },
    "subtitle": {
      "show": true,
      "y": -94,
      "size": 20
    },
    "texts": [
      {
        "text": "SUPER  SELECT",
        "y": 74,
        "size": 40,
        "color": "#5A34B0"
      }
    ]
  },
  "buttons": {
    "pills": [
      {
        "action": "play",
        "label": "START"
      },
      {
        "action": "options",
        "label": "OPTIONS"
      },
      {
        "action": "flip",
        "label": "FLIP"
      },
      {
        "action": "shelf",
        "label": "STYLE"
      }
    ],
    "corners": true
  }
}
)NX2STYLE",
     R"NX2STYLE(// Super (nx2-flow's own style): Wide grey cartridges in a row over a moving lavender check, purple words in pixels: the home menu a 16-bit console of 1990 might have had.

// Super: wide cartridges in a row, the chosen one in the middle, larger and lifted, the others smaller to the sides.
function layout(ctx) {
  var out = [], c = Math.round(ctx.position);
  for (var k = -5; k <= 5; k++) {
    var place = c + k;
    if (!ctx.loop && (place < 0 || place >= ctx.count)) continue;
    var d = place - ctx.position, ad = Math.abs(d), t = Math.min(ad, 1);
    var tall = 150 - 46 * t;
    var x = ctx.centerX + d * 250;
    if (x < -260 || x > ctx.screenWidth + 260) continue;
    var y = 330 - 26 * (1 - t) + 4 * Math.sin(ctx.time * 2 + place);
    // (the style's own model, "snes" in style.json: a wide grey cartridge, its picture on the label)
    out.push({ place: place, x: x, y: y, h: tall, model: 'snes', aspect: 1.42, outline: ad < 0.5, art: 'icon', reflect: false,
               yaw: -d * 0.22 + (ad < 0.5 ? 0.12 * Math.sin(ctx.time * 1.2) : 0), pitch: -0.10,
               shade: Math.min(0.35, 0.12 * ad), z: -ad });
  }
  return out;
}
)NX2STYLE"},
    {"boxes",
     R"NX2STYLE({
  "folders": true,
  "name": "Boxes",
  "author": "nx2-flow",
  "description": "A grid of near-square boxes, five across, going down without pages: in each, the game's picture and under it its name, maker, version and what it is.",
  "endless": false,
  "navigation": {
    "type": "grid",
    "columns": 5
  },
  "theme": "light",
  "colors": {
    "background": "#EEF0F3",
    "text": "#2C3138",
    "textDim": "#6E7680",
    "accent": "#3D7BFA",
    "surface": "#FFFFFF",
    "surfaceHi": "#FFFFFF",
    "badge": "#DDE2E8",
    "line": "#D0D6DD",
    "hintBar": "#E3E7EC"
  },
  "background": [
    {
      "type": "gradient",
      "top": "#F6F7F9",
      "bottom": "#E3E7EC",
      "from": 0,
      "to": 1
    },
    {
      "type": "grid",
      "color": "#E6E9ED",
      "size": 48,
      "line": 1
    }
  ],
  "cover": {
    "reflection": false,
    "float": false,
    "case": false,
    "outline": "#3D7BFA"
  },
  "text": {
    "header": true,
    "host": false,
    "counter": true,
    "title": false,
    "subtitle": false
  }
}
)NX2STYLE",
     R"NX2STYLE(// Boxes (nx2-flow's own style): A grid of near-square boxes, five across, going down without pages: in each, the game's picture and under it its name, maker, version and what it is.

// The row a grid shows first: the selected game's row kept in sight, the rows moving smoothly as it changes.
function firstRow(ctx, rows) {
  var lastRow = Math.floor((ctx.count - 1) / ctx.columns);
  var row = ctx.position / ctx.columns;
  return Math.max(0, Math.min(row - Math.floor(rows / 2), Math.max(0, lastRow - rows + 1)));
}

// Boxes: five across, two rows and a half in sight, going down without pages; in each box the game's picture, and under
// it, in the box, its facts.
function layout(ctx) {
  var cols = ctx.columns, rows = 2, out = [];
  var bw = 214, bh = 238, gx = 18, gy = 20, pic = 132, top = 74;
  var x0 = (ctx.screenWidth - (cols * bw + (cols - 1) * gx)) / 2 + bw / 2;
  var first = firstRow(ctx, rows);
  for (var i = 0; i < ctx.count; i++) {
    var row = Math.floor(i / cols), col = i % cols;
    var x = x0 + col * (bw + gx), y = top + bh / 2 + (row - first) * (bh + gy);
    if (y < -bh || y > 700) continue;
    var sel = i === ctx.selected;
    var grow = sel ? 1.04 : 1;
    var box = sel ? { pad: 1, radius: 18, top: '#FFFFFF', bottom: '#F3F6FA' } : { pad: 1, radius: 18, top: '#FCFDFE', bottom: '#F0F2F5' };
    out.push({ empty: true, place: i, x: x, y: y, h: bh * grow, aspect: bw / bh, plate: box, outline: sel, z: sel ? 10 : 0,
               label: { dx: 0, dy: pic / 2 - 8, size: 17, align: 'center', width: bw - 24, sub: false, fields: ['publisher', 'version', 'kind'], lineSize: 13 } });
    out.push({ place: i, x: x, y: y - bh / 2 + 16 + pic / 2 * grow, h: pic * grow, aspect: 1, depth: 0, plain: true, radius: 0.12,
               art: 'icon', crop: true, reflect: false, z: sel ? 11 : 1 });
  }
  return out;
}
)NX2STYLE"},
    {"front",
     R"NX2STYLE({
  "folders": false,
  "name": "Front",
  "author": "nx2-flow",
  "description": "A row of small square tiles at the top, the chosen one large with its name beside it; its own picture fills the screen, its name large at the bottom with a wide Play button: in the manner of a well-known console's home screen of 2020.",
  "endless": false,
  "navigation": {
    "type": "line"
  },
  "theme": "dark",
  "colors": {
    "background": "#0B0D12",
    "text": "#FFFFFF",
    "textDim": "#C9CDD6",
    "accent": "#FFFFFF",
    "surface": "#1C2029",
    "surfaceHi": "#2A303C",
    "badge": "#3A4150",
    "line": "#3A4150",
    "hintBar": "#151820"
  },
  "background": [
    {
      "type": "gradient",
      "top": "#10131A",
      "bottom": "#07080C",
      "from": 0,
      "to": 1
    },
    {
      "type": "selected",
      "fit": "cover",
      "fallback": "cover",
      "alpha": 1
    },
    {
      "type": "gradient",
      "top": "#000000B0",
      "bottom": "#00000040",
      "from": 0,
      "to": 0.42
    },
    {
      "type": "gradient",
      "top": "#00000040",
      "bottom": "#000000C8",
      "from": 0.42,
      "to": 1
    }
  ],
  "cover": {
    "reflection": false,
    "float": false,
    "case": false,
    "outline": "#FFFFFF"
  },
  "text": {
    "header": false,
    "host": false,
    "counter": false,
    "battery": false,
    "title": {
      "show": true,
      "x": 115,
      "y": 452,
      "size": 46,
      "align": "left",
      "width": 560,
      "lines": 2,
      "color": "#F2F3F5"
    },
    "subtitle": false,
    "texts": [
      {
        "text": "Games",
        "x": 60,
        "y": 52,
        "size": 26,
        "color": "#FFFFFF"
      },
      {
        "text": "Media",
        "x": 192,
        "y": 52,
        "size": 26,
        "color": "#9AA0AC"
      },
      {
        "text": "{time12} {ampm}",
        "x": 1222,
        "y": 54,
        "size": 28,
        "color": "#F2F3F5",
        "align": "right"
      },
      {
        "text": "{count} games",
        "x": 140,
        "y": 703,
        "size": 17,
        "color": "#C9CDD6"
      }
    ]
  },
  "panels": [
    {
      "type": "box",
      "x": 115,
      "y": 655,
      "w": 300,
      "h": 80,
      "radius": 12,
      "top": "#1C202ACC",
      "bottom": "#14171ECC"
    }
  ],
  "buttons": {
    "pills": false,
    "corners": false,
    "x": "start_settings",
    "y": "options",
    "items": [
      {
        "action": "views",
        "x": 70,
        "y": 120,
        "size": 70,
        "shape": "rounded",
        "background": "#1C2029E6",
        "color": "#3D8BF2",
        "icon": "shelf",
        "shadow": false
      },
      {
        "action": "views",
        "x": 862,
        "y": 42,
        "size": 46,
        "background": "#00000000",
        "color": "#F2F3F5",
        "icon": "search",
        "shadow": false
      },
      {
        "action": "settings",
        "x": 930,
        "y": 42,
        "size": 46,
        "background": "#00000000",
        "color": "#F2F3F5",
        "icon": "gear",
        "shadow": false
      },
      {
        "action": "shelf",
        "x": 998,
        "y": 42,
        "size": 44,
        "shape": "rounded",
        "background": "#F2F3F5",
        "color": "#20242C",
        "icon": "user",
        "shadow": false
      },
      {
        "action": "exit",
        "x": 1060,
        "y": 42,
        "size": 40,
        "background": "#00000000",
        "color": "#9AA0AC",
        "icon": "power",
        "shadow": false
      },
      {
        "action": "play",
        "x": 227,
        "y": 588,
        "size": 48,
        "w": 224,
        "h": 48,
        "shape": "circle",
        "background": "#FFFFFF2E",
        "color": "#FFFFFF",
        "text": "Play",
        "textSize": 22,
        "shadow": false
      },
      {
        "action": "options",
        "x": 372,
        "y": 588,
        "size": 48,
        "shape": "circle",
        "background": "#FFFFFF2E",
        "color": "#FFFFFF",
        "icon": "more",
        "shadow": false
      }
    ]
  },
  "music": {
    "perGame": true,
    "volume": 0.6
  },
  "cursor": {
    "shape": "arrow"
  }
}
)NX2STYLE",
     R"NX2STYLE(// Front (nx2-flow's own style): A row of small square tiles at the top, the chosen one large with its name beside it; its own picture fills the screen, its name large at the bottom with a wide Play button: in the manner of a well-known console's home screen of 2020.

// Front: the chosen game always at the left of the row, large, its name beside it; the rest small after it; the ones before it
// gone to the left. (Its picture, its name, its buttons: style.json.)
function layout(ctx) {
  var out = [];
  var left = 115, top = 84, big = 112, small = 70, gap = 10, step = small + 8;
  for (var i = 0; i < ctx.count; i++) {
    var d = i - ctx.position;
    if (d < -1.2) continue;
    var t = Math.max(0, Math.min(1, Math.abs(d)));      // (0 the chosen one, 1 a small one)
    var size = big + (small - big) * t;
    var x;
    if (d <= 0) x = left + big / 2 + d * (big + gap);    // (going off to the left)
    else if (d < 1) x = left + big / 2 + d * (big / 2 + gap + small / 2);
    else x = left + big + gap + small / 2 + (d - 1) * step;
    if (x > ctx.screenWidth + small) continue;
    var sel = i === ctx.selected;
    var item = { place: i, x: x, y: top + size / 2, h: size, aspect: 1, depth: 0, plain: true, radius: 0.09, art: 'icon',
                 crop: true, reflect: false, outline: sel && t < 0.3, shade: d < 0 ? Math.min(0.8, -d) : 0, z: sel ? 10 : 0 };
    if (sel && t < 0.5) {
      // (its name beside it, under the small ones)
      item.label = { dx: big / 2 + 14, dy: big / 2 - 20, size: 21, align: 'left', sub: false, width: 760 };
    }
    out.push(item);
  }
  return out;
}
)NX2STYLE"},
};
