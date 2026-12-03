// Front (nx2-flow's own style): A row of small square tiles at the top, the chosen one large with its name beside it; its own picture fills the screen, its name large at the bottom with a wide Play button: in the manner of a well-known console's home screen of 2020.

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
