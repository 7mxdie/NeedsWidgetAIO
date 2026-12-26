// Needs Widget AIO - HUD layer, frame 1 of _root.
// Ten icons (hunger, cold, fatigue, stress, dirt, encumbrance, thirst, wetness,
// vitality, disease), in the order of the dll's need ids, then eight slots for
// extra icons from addon files, whose pictures the dll names with setArt.
//
// NeedsWidget.dll drives everything through setShape, setStyle, setNumbers, setLayout,
// setIcon, setShown and setArt. The only thing that runs on its own is the pulse on an icon at its
// worst stage (pulseTick, every frame).
//
// No art lives in this file. Each icon loads two pictures from icons/: a frame
// (frame_ring.swf or frame_bar.swf, named by setStyle, or none for the Icon only
// look) and its glyph (hunger.swf, cold.swf ...). Both are plain shapes with no
// code, drawn on a 64 x 64 canvas. A reskin replaces those files and
// NeedsWidget.ini and never touches this one. Only the meter's fill is drawn
// here, because it moves.
//
// Functions come first and the setup code last. FFDec's compiler does NOT hoist
// function definitions the way Adobe's does, so calling one above its definition
// silently does nothing (found in Ruffle: the TEST1 icon drew nothing).

// Moves the pen along a circle of radius r, clockwise from angle a0 to a1
// (radians, 0 = 12 o'clock), in curve steps of 45 degrees or less.
function arcTo(mc, r, a0, a1)
{
	var steps = Math.ceil(Math.abs(a1 - a0) / (Math.PI / 4));
	if (steps < 1)
	{
		steps = 1;
	}
	var step = (a1 - a0) / steps;
	var k = r / Math.cos(step / 2);
	for (var i = 0; i < steps; i++)
	{
		var mid = a0 + step * (i + 0.5);
		var end = a0 + step * (i + 1);
		mc.curveTo(Math.sin(mid) * k, -Math.cos(mid) * k, Math.sin(end) * r, -Math.cos(end) * r);
	}
}

// A band between two radii, from angle a0 to a1.
function drawBand(mc, rOut, rIn, a0, a1, color, alpha)
{
	mc.beginFill(color, alpha);
	mc.moveTo(Math.sin(a0) * rOut, -Math.cos(a0) * rOut);
	arcTo(mc, rOut, a0, a1);
	mc.lineTo(Math.sin(a1) * rIn, -Math.cos(a1) * rIn);
	arcTo(mc, rIn, a1, a0);
	mc.lineTo(Math.sin(a0) * rOut, -Math.cos(a0) * rOut);
	mc.endFill();
}

function drawRect(mc, x, y, w, h, color, alpha)
{
	mc.beginFill(color, alpha);
	mc.moveTo(x, y);
	mc.lineTo(x + w, y);
	mc.lineTo(x + w, y + h);
	mc.lineTo(x, y + h);
	mc.lineTo(x, y);
	mc.endFill();
}

function drawDot(mc, r, color, alpha)
{
	mc.beginFill(color, alpha);
	mc.moveTo(0, -r);
	arcTo(mc, r, 0, Math.PI * 2);
	mc.endFill();
}

function stageColor(stage)
{
	if (stage < 0)
	{
		stage = 0;
	}
	if (stage > 5)
	{
		stage = 5;
	}
	return stageColors[stage];
}

// 3.1 (FutureFerrari): an icon can have its own six colours (setIconColors); the rest use the
// scheme's. Everything that colours an icon by its stage asks here.
function iconColor(o)
{
	var s = o.stage < 0 ? 0 : (o.stage > 5 ? 5 : o.stage);
	if (o.colors != undefined)
	{
		return o.colors[s];
	}
	return stageColors[s];
}

// 3.0 icon styles (swf/styles, docs/STYLES.md). setShape tells the widget how a style's meter
// is drawn; setStyle's look "shape" then uses it. Numbers come in icon units, centred on 0,0.
// A list of points is "x,y x,y ..."; several lists are split by "|" (";" starts an ini comment).
function parsePoints(text)
{
	var out = [];
	var items = text.split(" ");
	for (var k = 0; k < items.length; k++)
	{
		var xy = items[k].split(",");
		if (xy.length == 2)
		{
			out.push({x: Number(xy[0]), y: Number(xy[1])});
		}
	}
	return out;
}

function parseNumbers(text)
{
	var out = text.split(",");
	for (var k = 0; k < out.length; k++)
	{
		out[k] = Number(out[k]);
	}
	return out;
}

function fillPoints(mc, p, color, alpha)
{
	mc.beginFill(color, alpha);
	mc.moveTo(p[0].x, p[0].y);
	for (var n = 1; n < p.length; n++)
	{
		mc.lineTo(p[n].x, p[n].y);
	}
	mc.lineTo(p[0].x, p[0].y);
	mc.endFill();
}

// kind: ring, trace, bar, steps, level, glyph or none. width: the line's width (steps: 0 = filled
// shapes). geometry: ring "cx,cy,r,start" (start in degrees clockwise from 12 o'clock), bar
// "x,y,length,height", trace a list of points, steps and level several. by: bar "left" or
// "centre", steps "stage" or "share". alpha: level's fill. glyph: a fixed glyph colour, or -1 for
// the stage colour. tintFrame: the frame takes the stage colour (Signal).
function setShape(kind, width, geometry, by, alpha, glyph, tintFrame)
{
	shape = {kind: kind, w: width, by: by, alpha: alpha, glyph: glyph, tintFrame: tintFrame, nums: [], parts: [], length: 0, top: 0, bottom: 0};
	if (kind == "ring" || kind == "bar")
	{
		shape.nums = parseNumbers(geometry);
	}
	else if (kind == "trace" || kind == "steps" || kind == "level")
	{
		var lists = geometry.split("|");
		for (var k = 0; k < lists.length; k++)
		{
			shape.parts.push(parsePoints(lists[k]));
		}
	}
	if (kind == "trace")
	{
		var p = shape.parts[0];
		for (var n = 1; n < p.length; n++)
		{
			var dx = p[n].x - p[n - 1].x;
			var dy = p[n].y - p[n - 1].y;
			shape.length += Math.sqrt(dx * dx + dy * dy);
		}
	}
	if (kind == "level")
	{
		shape.top = 1000;
		shape.bottom = -1000;
		for (var q = 0; q < shape.parts.length; q++)
		{
			for (var r = 0; r < shape.parts[q].length; r++)
			{
				shape.top = Math.min(shape.top, shape.parts[q][r].y);
				shape.bottom = Math.max(shape.bottom, shape.parts[q][r].y);
			}
		}
	}
	for (var i = 0; i < ICON_COUNT; i++)
	{
		var c = icons[i].clip;
		c.meter.setMask(null);
		var mask = c.createEmptyMovieClip("meterMask", 12);
		if (kind == "level")
		{
			for (var s = 0; s < shape.parts.length; s++)
			{
				fillPoints(mask, shape.parts[s], 0xFFFFFF, 100);
			}
			c.meter.setMask(mask);
		}
		if (kind == "glyph" && icons[i].art2Name != ICON_NAMES[i])
		{
			loadPicture(i, "art2", 0);
		}
	}
}

function linePoints(mc, p)
{
	mc.moveTo(p[0].x, p[0].y);
	for (var n = 1; n < p.length; n++)
	{
		mc.lineTo(p[n].x, p[n].y);
	}
}

// The part of a style's meter that shows at fraction f.
function drawShapeMeter(o, m, f, color)
{
	var k = shape.kind;
	var g = shape.nums;
	if (k == "ring")
	{
		m._x = g[0];
		m._y = g[1];
		var a0 = g[3] * Math.PI / 180;
		drawBand(m, g[2] + shape.w / 2, g[2] - shape.w / 2, a0, a0 + Math.PI * 2 * f, color, 100);
	}
	else if (k == "bar")
	{
		var length = g[2] * f;
		drawRect(m, shape.by == "centre" ? g[0] + (g[2] - length) / 2 : g[0], g[1], length, g[3], color, 100);
	}
	else if (k == "trace")
	{
		var p = shape.parts[0];
		var left = shape.length * f;
		m.lineStyle(shape.w, color, 100, false, "normal", "round", "round");
		m.moveTo(p[0].x, p[0].y);
		for (var n = 1; n < p.length && left > 0; n++)
		{
			var dx = p[n].x - p[n - 1].x;
			var dy = p[n].y - p[n - 1].y;
			var seg = Math.sqrt(dx * dx + dy * dy);
			var t = seg > left ? left / seg : 1;
			m.lineTo(p[n - 1].x + dx * t, p[n - 1].y + dy * t);
			left -= seg;
		}
		m.lineStyle();
	}
	else if (k == "steps")
	{
		var parts = shape.parts;
		var share = o.fraction > 1 ? 1 : (o.fraction < 0 ? 0 : o.fraction);
		var lit = shape.by == "stage" ? Math.ceil(o.stage * parts.length / 5) : Math.round(share * parts.length);
		for (var s = 0; s < lit && s < parts.length; s++)
		{
			if (shape.w > 0)
			{
				m.lineStyle(shape.w, color, 100, false, "normal", "round", "round");  // round like the frame's own unlit pieces
				linePoints(m, parts[s]);
				m.lineStyle();
			}
			else
			{
				fillPoints(m, parts[s], color, 100);
			}
		}
	}
	else if (k == "level")
	{
		var y = shape.bottom - (shape.bottom - shape.top) * f;
		drawRect(m, -40, y, 80, shape.bottom - y + 1, color, shape.alpha);
	}
	else if (k == "glyph")
	{
		// Hollow: a second copy of the glyph in the stage colour, shown from the bottom up.
		var mask = o.clip.art2Mask;
		mask.clear();
		var top = style.artY - style.artSize / 2;
		var level = top + style.artSize * (1 - f);
		drawRect(mask, -40, level, 80, top + style.artSize - level + 1, 0xFFFFFF, 100);
		o.clip.art2.setMask(mask);
		o.clip.art2._visible = f > 0;
	}
}

function drawMeter(i)
{
	var o = icons[i];
	var m = o.clip.meter;
	m.clear();
	m._x = 0;
	m._y = 0;
	o.clip.art2._visible = false;
	var f = o.fraction > 1 ? 1 : o.fraction;
	if (style.look == "shape" && shape.kind == "steps")
	{
		f = 1;  // steps light by stage or share in drawShapeMeter, even at 0
	}
	if (f < 0)
	{
		f = 0;
	}
	if ((f <= 0 && !(style.look == "shape" && shape.kind == "glyph")) || style.look == "icon")
	{
		return;
	}
	var color = iconColor(o);
	if (style.look == "shape")
	{
		drawShapeMeter(o, m, f, color);
		return;
	}
	if (style.look == "ring")
	{
		var half = style.ringWidth / 2;
		drawBand(m, style.ringRadius + half, style.ringRadius - half, 0, Math.PI * 2 * f, color, 100);
	}
	else if (style.look == "fill")
	{
		// 2.9.0 (AspardMG): the inside of the ring fills from the bottom like a level,
		// behind the glyph. The level line cuts the circle at angle a either side of
		// 12 o'clock's opposite; the fill runs round the bottom between those points.
		var r = style.ringRadius - style.ringWidth / 2;
		var y0 = r - 2 * r * f;
		var a = Math.acos(-y0 / r);
		m.beginFill(color, 40);
		m.moveTo(Math.sin(a) * r, -Math.cos(a) * r);
		arcTo(m, r, a, Math.PI * 2 - a);
		m.lineTo(Math.sin(a) * r, -Math.cos(a) * r);
		m.endFill();
	}
	else
	{
		drawRect(m, style.barLeft, style.barTop, style.barLength * f, style.barHeight, color, 100);
	}
}

// Multiplies the glyph's colours by the stage colour: white art comes out in
// exactly that colour, the dark glow round it stays dark.
// The glyph's colour: a style's own fixed colour, or the stage's (white if the player
// switched Colour the icons off).
function artColor(o)
{
	if (style.look == "shape" && shape.glyph >= 0)
	{
		return shape.glyph;
	}
	return style.tintArt ? iconColor(o) : 0xFFFFFF;
}

function multiply(mc, c, boost)
{
	// The frame clip only exists once its picture starts loading (TEST29 log: "Invalid movie clip path").
	if (mc == undefined)
	{
		return;
	}
	new Color(mc).setTransform({ra: (c >> 16 & 255) / 2.55, ga: (c >> 8 & 255) / 2.55, ba: (c & 255) / 2.55, aa: 100, rb: boost, gb: boost, bb: boost, ab: 0});
}

function applyTint(i)
{
	var o = icons[i];
	multiply(o.clip.art, artColor(o), 0);
	multiply(o.clip.art2, iconColor(o), 0);
	multiply(o.clip.frame, style.look == "shape" && shape.tintFrame ? iconColor(o) : 0xFFFFFF, 0);
	o.clip.label.textColor = numberStyle.tint ? iconColor(o) : 0xFFFFFF;
}

// The numbers (TEST9, Tom: bigger, moved about, and easier to see). sizePct scales
// the text from its 16-unit base, tint colours it like its icon, dx nudges it
// sideways in icon units. Its height is the dll's, through setStyle's labelY.
// edge (2.3.0, phbd01): a dark edge round the text; missing means on.
// align (2.4.0, phbd01, for vertical HUDs): 0 or missing centred on the icon, 1 the
// text starts at the icon's middle + dx, 2 it ends there. Names then line up.
// font (2.6.0, HjalmarSeavuulf): a fontconfig.txt name; missing keeps the one set below.
function setNumbers(sizePct, tint, dx, edge, align, font)
{
	if (font != undefined && font != "")
	{
		labelFormat.font = font;
	}
	var k = sizePct / 100;
	var left = align == 1 ? dx : (align == 2 ? dx - LABEL_W * k : LABEL_X * k + dx);
	numberStyle = {size: sizePct, tint: tint, dx: dx, edge: edge != false, left: left};
	labelFormat.size = LABEL_SIZE * k;
	labelFormat.align = align == 1 ? "left" : (align == 2 ? "right" : "center");
	for (var i = 0; i < ICON_COUNT; i++)
	{
		var l = icons[i].clip.label;
		l._x = left + icons[i].ndx;
		l._width = LABEL_W * k;
		l._height = LABEL_H * k;
		l.setNewTextFormat(labelFormat);
		l.setTextFormat(labelFormat);
		applyTint(i);
		syncEdge(i);
	}
}

// The dark edge round a text: eight black copies behind it, all round it and close enough that
// nothing shows between them and the letters (4.0: the four further out left gaps, Tom).
// Filters would be neater, but plain text fields draw the same in every Scaleform build.
function makeEdge(clip, depth, format, w, h)
{
	var g = clip.createEmptyMovieClip("edge", depth);
	for (var e = 0; e < EDGE_X.length; e++)
	{
		g.createTextField("t" + e, e + 1, EDGE_X[e], EDGE_Y[e], w, h);
		var t = g["t" + e];
		t.embedFonts = true;
		t.selectable = false;
		t.setNewTextFormat(format);
		t.textColor = 0x000000;
		t.text = "";
	}
}

// Puts the edge g behind the text field l; k is that text's scale.
function setEdge(g, l, k, format)
{
	g._x = l._x;
	g._y = l._y;
	for (var e = 0; e < EDGE_X.length; e++)
	{
		var t = g["t" + e];
		t._x = EDGE_X[e] * k;
		t._y = EDGE_Y[e] * k;
		t._width = l._width;
		t._height = l._height;
		t.setNewTextFormat(format);
		t.setTextFormat(format);
		t.text = l.text;
		t.textColor = 0x000000;
	}
}

function syncEdge(i)
{
	var c = icons[i].clip;
	setEdge(c.edge, c.label, numberStyle.size / 100, labelFormat);
	c.edge._visible = c.label._visible && numberStyle.edge;
}

function placeClip(i, art)
{
	var o = icons[i];
	if (o.source == "fallback")
	{
		art._xscale = 100;
		art._yscale = 100;
		art._x = 0;
		art._y = style.artY;
		return;
	}
	art._xscale = style.artSize / ART_CANVAS * 100;
	art._yscale = art._xscale;
	art._x = -style.artSize / 2;
	art._y = style.artY - style.artSize / 2;
}

function placeArt(i)
{
	placeClip(i, icons[i].clip.art);
	placeClip(i, icons[i].clip.art2);
}

function pictureLoaded(i, kind, attempt, path)
{
	var o = icons[i];
	if (kind == "art")
	{
		o.source = ART_PATHS[attempt];
		placeArt(i);
		applyTint(i);
		artDone++;
	}
	else if (kind == "art2")
	{
		placeArt(i);
		applyTint(i);
		drawMeter(i);
	}
	else
	{
		o.frameSource = ART_PATHS[attempt];
		o.clip.frame._x = -ART_CANVAS / 2;
		o.clip.frame._y = -ART_CANVAS / 2;
		applyTint(i);
		frameDone++;
	}
	trace("NeedsWidget: loaded " + path);
}

// Loads icons/<file>.swf into the icon's "frame" or "art" clip. How Skyrim
// resolves a relative path from this movie is not pinned down, so each of
// ART_PATHS is tried in turn; the first that loads wins and the log says which.
function loadPicture(i, kind, attempt)
{
	var o = icons[i];
	var file = kind == "frame" ? style.frame : ICON_NAMES[i];
	var target = o.clip.createEmptyMovieClip(kind, kind == "frame" ? 1 : (kind == "art" ? 3 : 11));
	if (kind == "art2")
	{
		// Hollow's coloured copy: loaded only for that style, never a fallback dot.
		o.art2Name = file;
		target._visible = false;
		if (file == "" || attempt >= ART_PATHS.length)
		{
			return;
		}
	}
	if (kind == "frame" && (file == undefined || file == ""))
	{
		o.frameSource = "none";
		frameDone++;
		return;
	}
	if (kind == "art" && file == "")
	{
		// An extra slot no addon has filled (yet): nothing to load, never shown.
		o.source = "none";
		artDone++;
		return;
	}
	if (attempt >= ART_PATHS.length)
	{
		trace("NeedsWidget: could not load " + file + ".swf from any path");
		if (kind == "art")
		{
			// No glyph anywhere: a plain dot, so the icon still shows.
			drawDot(target, 9, 0xFFFFFF, 100);
			o.source = "fallback";
			placeArt(i);
			applyTint(i);
			artDone++;
		}
		else
		{
			o.frameSource = "none";
			frameDone++;
		}
		return;
	}
	var path = ART_PATHS[attempt] + file + ".swf";
	var listener = {index: i, kind: kind, attempt: attempt, path: path};
	listener.onLoadInit = function(clip)
	{
		pictureLoaded(this.index, this.kind, this.attempt, this.path);
	};
	listener.onLoadError = function(clip, error)
	{
		loadPicture(this.index, this.kind, this.attempt + 1);
	};
	var loader = new MovieClipLoader();
	loader.addListener(listener);
	o[kind + "Loader"] = loader;
	loader.loadClip(path, target);
}

// An extra icon's picture, icons/<name>.swf, as named in its addon file. The
// dll calls this once per extra icon after the movie loads; the same name again
// does nothing.
function setArt(i, name)
{
	if (ICON_NAMES[i] == name)
	{
		return;
	}
	ICON_NAMES[i] = name;
	icons[i].source = undefined;
	loadPicture(i, "art", 0);
	if (shape.kind == "glyph")
	{
		loadPicture(i, "art2", 0);
	}
}

// look: "ring", "bar", "icon", "fill", or "shape" for a 3.0 style (setShape first). frame: picture
// name in icons/, "" for none.
// Sizes are in icon units: the icon is 64 across, centred on 0,0.
// c0-c5 are the stage colours, best to worst, already picked from the player's
// colour scheme by the dll. pulse: fade an icon at its worst stage in and out.
function setStyle(look, frame, artSize, artY, ringRadius, ringWidth, barLeft, barTop, barLength, barHeight, labelY, tintArt, c0, c1, c2, c3, c4, c5, pulse)
{
	var reload = frame != style.frame;
	style = {look: look, frame: frame, artSize: artSize, artY: artY, ringRadius: ringRadius, ringWidth: ringWidth, barLeft: barLeft, barTop: barTop, barLength: barLength, barHeight: barHeight, labelY: labelY, tintArt: tintArt, pulse: pulse};
	stageColors = [c0, c1, c2, c3, c4, c5];
	for (var i = 0; i < ICON_COUNT; i++)
	{
		if (look != "shape")
		{
			// A style's liquid mask must not cut a classic look's meter.
			icons[i].clip.meter.setMask(null);
			icons[i].clip.meterMask.clear();
		}
		if (reload)
		{
			loadPicture(i, "frame", 0);
		}
		placeArt(i);
		applyTint(i);
		drawMeter(i);
		icons[i].clip.label._y = labelY + icons[i].ndy;
		syncEdge(i);
	}
}

// Positions are percentages of the visible screen, so the same numbers work on
// 16:9 and ultrawide. visibleRect is a Scaleform extension (the setup code
// switches extensions on); fall back to the stage size if it is missing. The log
// says which was used, once, and again only if it changes.
function visibleArea()
{
	var r = Stage["visibleRect"];
	var a = {x: 0, y: 0, w: BASE_W, h: BASE_H, via: "stage size"};
	if (r != undefined && r.width > 0)
	{
		a = {x: r.x, y: r.y, w: r.width, h: r.height, via: "visibleRect"};
	}
	var text = a.x + "," + a.y + " " + a.w + "x" + a.h + " from " + a.via;
	if (text != areaLogged)
	{
		areaLogged = text;
		trace("NeedsWidget: screen area " + text);
	}
	return a;
}

// dx, dy: an extra offset in this movie's own units (an icon is 64 across at
// 100%), so a row or column can be spaced in icon sizes whatever the screen's
// shape. The dll works the offsets out; missing means none.
// ndx, ndy (2.9.0, phbd01): this icon's number moved from where setNumbers and
// setStyle put every number, in icon units; missing means none.
function setLayout(i, xPct, yPct, sizePct, alphaPct, showNumber, dx, dy, ndx, ndy)
{
	var c = icons[i].clip;
	var a = visibleArea();
	if (dx == undefined)
	{
		dx = 0;
	}
	if (dy == undefined)
	{
		dy = 0;
	}
	icons[i].ndx = ndx == undefined ? 0 : ndx;
	icons[i].ndy = ndy == undefined ? 0 : ndy;
	c.label._x = numberStyle.left + icons[i].ndx;
	c.label._y = style.labelY + icons[i].ndy;
	c._x = a.x + a.w * xPct / 100 + dx;
	c._y = a.y + a.h * yPct / 100 + dy;
	c._xscale = sizePct;
	c._yscale = sizePct;
	icons[i].baseAlpha = alphaPct;
	c._alpha = alphaPct * (icons[i].fadeNow == undefined ? 100 : icons[i].fadeNow) / 100;
	c.label._visible = showNumber;
	syncEdge(i);
}

// 4.0 Pinned items: a row of its own, how many lockpicks, potions and so on you carry. The dll
// works out what shows, where along the row (dx, dy in icon units) and in which colours; the
// picture has its kind's colour and only the number follows how many are left.
function placePin(i)
{
	var p = pins[i];
	var art = p.clip.art;
	if (p.source == "fallback")
	{
		art._xscale = 100;
		art._yscale = 100;
		art._x = 0;
		art._y = pinLook.artY;
		return;
	}
	art._xscale = pinLook.artSize / ART_CANVAS * 100;
	art._yscale = art._xscale;
	art._x = -pinLook.artSize / 2;
	art._y = pinLook.artY - pinLook.artSize / 2;
}

function pinLoaded(i, kind, path)
{
	var p = pins[i];
	if (kind == "art")
	{
		p.source = path;
		placePin(i);
		multiply(p.clip.art, p.color, 0);
		pinDone++;
	}
	else
	{
		p.clip.frame._x = -ART_CANVAS / 2;
		p.clip.frame._y = -ART_CANVAS / 2;
	}
	p.clip[kind]._alpha = p.alpha;  // colouring it, or a new clip, put this back to 100
	trace("NeedsWidget: loaded " + path);
}

// Like loadPicture, for a pinned item: each of ART_PATHS in turn.
function loadPin(i, kind, file, attempt)
{
	var p = pins[i];
	var target = p.clip.createEmptyMovieClip(kind, kind == "frame" ? 1 : 3);
	if (file == undefined || file == "")
	{
		return;
	}
	if (attempt >= ART_PATHS.length)
	{
		trace("NeedsWidget: could not load " + file + ".swf from any path");
		if (kind == "art")
		{
			drawDot(target, 9, 0xFFFFFF, 100);
			p.source = "fallback";
			placePin(i);
			multiply(target, p.color, 0);
		}
		return;
	}
	var path = ART_PATHS[attempt] + file + ".swf";
	var listener = {index: i, kind: kind, file: file, attempt: attempt, path: path};
	listener.onLoadInit = function(clip)
	{
		pinLoaded(this.index, this.kind, this.path);
	};
	listener.onLoadError = function(clip, error)
	{
		loadPin(this.index, this.kind, this.file, this.attempt + 1);
	};
	var loader = new MovieClipLoader();
	loader.addListener(listener);
	p[kind + "Loader"] = loader;
	loader.loadClip(path, target);
}

// The number and its dark edge, as on the icons.
function placePinText(i)
{
	var p = pins[i];
	var k = pinLook.numberSize / 100;
	var x = pinLook.align == 1 ? pinLook.textX : (pinLook.align == 2 ? pinLook.textX - LABEL_W * k : pinLook.textX - LABEL_W * k / 2);
	var l = p.clip.label;
	l._x = x;
	l._y = pinLook.textY;
	l._width = LABEL_W * k;
	l._height = LABEL_H * k;
	l.setNewTextFormat(pinFormat);
	l.setTextFormat(pinFormat);
	l.text = p.text;
	l.textColor = p.textColor;
	setEdge(p.clip.edge, l, k, pinFormat);
}

// x, y: the row's fixed point, percent of the visible screen. align: 0 the number is centred on
// textX, 1 it starts there, 2 it ends there.
function setPinnedLook(xPct, yPct, sizePct, alphaPct, frame, artSize, artY, textX, textY, numberSize, align, font)
{
	var a = visibleArea();
	var reload = frame != pinLook.frame;
	pinLook = {frame: frame, artSize: artSize, artY: artY, textX: textX, textY: textY, numberSize: numberSize, align: align, alpha: alphaPct};
	pinned._x = a.x + a.w * xPct / 100;
	pinned._y = a.y + a.h * yPct / 100;
	pinned._xscale = sizePct;
	pinned._yscale = sizePct;
	pinned._alpha = alphaPct * pinFade.now / 100;
	if (font != undefined && font != "")
	{
		pinFormat.font = font;
	}
	pinFormat.size = LABEL_SIZE * numberSize / 100;
	pinFormat.align = align == 1 ? "left" : (align == 2 ? "right" : "center");
	for (var i = 0; i < PIN_COUNT; i++)
	{
		if (reload)
		{
			loadPin(i, "frame", pins[i].art == "" ? "" : frame, 0);
		}
		placePin(i);
		placePinText(i);
	}
}

function setPinnedItem(i, visible, art, color, dx, dy, text, textColor, alphaPct)
{
	var p = pins[i];
	p.clip._visible = visible;
	if (!visible)
	{
		return;
	}
	p.color = color;
	if (art != p.art)
	{
		// The first time this kind shows: its frame too, so the kinds nobody uses load nothing.
		var first = p.art == "";
		p.art = art;
		p.source = undefined;
		if (first)
		{
			loadPin(i, "frame", pinLook.frame, 0);
		}
		loadPin(i, "art", art, 0);
	}
	multiply(p.clip.art, color, 0);
	p.clip._x = dx;
	p.clip._y = dy;
	p.clip.art._alpha = alphaPct;
	p.clip.frame._alpha = alphaPct;
	p.alpha = alphaPct;
	p.text = text;
	p.textColor = textColor;
	placePinText(i);
}

// 0 hides the row, 100 shows it, over ms. pulseTick runs it.
function setPinnedFade(toPct, ms)
{
	pinFade = {from: pinFade.now, to: toPct, start: getTimer(), ms: ms, now: ms <= 0 ? toPct : pinFade.now};
	pinned._alpha = pinLook.alpha * pinFade.now / 100;
	pinned._visible = toPct > 0 || pinFade.now > 0;
}

function pinnedTick(now)
{
	if (pinFade.ms <= 0)
	{
		return;
	}
	var f = Math.min(1, (now - pinFade.start) / pinFade.ms);
	pinFade.now = pinFade.from + (pinFade.to - pinFade.from) * f;
	pinned._alpha = pinLook.alpha * pinFade.now / 100;
	if (f >= 1)
	{
		pinFade.ms = 0;
		pinned._visible = pinFade.to > 0;
	}
}

// The whole row as one spot for the drag screen, after the needs' ids; "" when it isn't showing.
function pinnedSpot(a)
{
	var minX = 100000;
	var maxX = -100000;
	var minY = 100000;
	var maxY = -100000;
	for (var i = 0; i < PIN_COUNT; i++)
	{
		var c = pins[i].clip;
		if (c._visible)
		{
			minX = Math.min(minX, c._x - 32);
			maxX = Math.max(maxX, c._x + 32);
			minY = Math.min(minY, c._y - 32);
			maxY = Math.max(maxY, c._y + 32);
		}
	}
	if (!pinned._visible || maxX < minX)
	{
		return "";
	}
	var k = pinned._xscale / 100;
	return ICON_COUNT + "," + (pinned._x + (minX + maxX) / 2 * k - a.x) / a.w + "," + (pinned._y + (minY + maxY) / 2 * k - a.y) / a.h + "," + (maxX - minX) / 2 * k / a.w + "," + (maxY - minY) / 2 * k / a.h + ";";
}

// Where each icon on screen is, as shares of the screen: "id,x,y,halfW,halfH;" for
// each one showing, x and y its centre. The dll asks every frame while the
// settings' drag screen is open, and puts a handle there.
function spots()
{
	var a = visibleArea();
	var out = pinnedSpot(a);
	if (!needs._visible)
	{
		return out;
	}
	for (var i = 0; i < ICON_COUNT; i++)
	{
		var c = icons[i].clip;
		if (c._visible)
		{
			var half = ART_CANVAS / 2 * c._xscale / 100;
			out += i + "," + (c._x - a.x) / a.w + "," + (c._y - a.y) / a.h + "," + half / a.w + "," + half / a.h + ";";
		}
	}
	return out;
}

function setIcon(i, visible, fraction, stage, label)
{
	var o = icons[i];
	o.clip._visible = visible;
	if (fraction != o.fraction || stage != o.stage)
	{
		o.fraction = fraction;
		o.stage = stage;
		drawMeter(i);
		applyTint(i);
		drawPips(i);
		if (o.trend != 0 && o.trend != undefined)
		{
			setTrend(i, o.trend);
		}
	}
	if (o.clip.label.text != label)
	{
		o.clip.label.text = label;
		syncEdge(i);
	}
}

function setShown(shown)
{
	needs._visible = shown;
}

// TEST10: fade the whole widget to alphaPct over ms (0 = at once). pulseTick runs it.
function setFade(alphaPct, ms)
{
	fade = {from: needs._alpha, to: alphaPct, start: getTimer(), ms: ms};
	if (ms <= 0)
	{
		needs._alpha = alphaPct;
	}
}

// TEST10: a need just got worse. Its glyph flashes bright and settles back over
// FLASH_MS. pulseTick runs it. kind 1 (3.0, Flash when better): a softer flash.
function flash(i, kind)
{
	icons[i].flashAt = getTimer();
	icons[i].flashPeak = kind == 1 ? FLASH_SOFT : FLASH_BRIGHT;
}

// 3.0 Stage callout: the new stage's name beside the icon for ms, then it fades.
// The new stage's name for ms (Tom, TEST33: not seen; beside the icon, the next icon in a row
// covered it). Its own layer above every icon: over the icon in a row or free layout, beside it
// in a column (side true), kept inside the screen, with a dark edge like the numbers.
function callout(i, text, ms, side)
{
	var o = icons[i];
	var g = calls["call" + i];
	var a = visibleArea();
	var half = 32 * o.clip._xscale / 100;
	g.label.text = text;
	g.label.textColor = iconColor(o);
	setEdge(g.edge, g.label, 1, callFormat);
	var w = g.label.textWidth + 6;
	var gx = o.clip._x - w / 2;
	var gy = o.clip._y - half - 26;
	if (gy < a.y + 2)
	{
		gy = o.clip._y + half + 4;
	}
	if (side == true)
	{
		gx = o.clip._x + half + 6;
		gy = o.clip._y - 11;
	}
	if (side == true && gx + w > a.x + a.w)
	{
		gx = o.clip._x - half - 6 - w;
	}
	g._x = Math.max(a.x + 2, Math.min(gx, a.x + a.w - w - 2));
	g._y = gy;
	g._visible = true;
	g._alpha = 100;
	o.callAt = getTimer();
	o.callMs = ms;
}

function calloutTick(i, now)
{
	var o = icons[i];
	if (o.callAt == undefined)
	{
		return;
	}
	var left = o.callMs - (now - o.callAt);
	var g = calls["call" + i];
	if (left <= 0)
	{
		o.callAt = undefined;
		g._visible = false;
		return;
	}
	g._alpha = left < 500 ? left / 5 : 100;
}

// 3.0 Stage pips, for colour-blind players: five small diamonds under each icon at y, one
// lit per stage, so the stage reads by count as well as colour.
function drawPips(i)
{
	var o = icons[i];
	var p = o.clip.pips;
	p.clear();
	if (!pipsOn)
	{
		return;
	}
	for (var n = 0; n < 5; n++)
	{
		var x = (n - 2) * 7;
		var lit = o.stage > n;
		p.beginFill(lit ? iconColor(o) : 0x000000, lit ? 100 : 45);
		p.moveTo(x, pipsY - 2.6);
		p.lineTo(x + 2.6, pipsY);
		p.lineTo(x, pipsY + 2.6);
		p.lineTo(x - 2.6, pipsY);
		p.lineTo(x, pipsY - 2.6);
		p.endFill();
	}
}

function setPips(on, y)
{
	pipsOn = on;
	pipsY = y;
	for (var i = 0; i < ICON_COUNT; i++)
	{
		drawPips(i);
	}
}

// 3.0 Trend arrow: dir 1 the need is getting worse (points up), -1 better (down), 0 none.
function setTrend(i, dir)
{
	var o = icons[i];
	var t = o.clip.trend;
	t.clear();
	o.trend = dir;
	if (dir == 0)
	{
		return;
	}
	var c = iconColor(o);
	var y = dir > 0 ? -27 : -19;
	t.beginFill(0x000000, 70);
	t.moveTo(26, y - dir * 6.5);
	t.lineTo(32.5, y + dir * 3.5);
	t.lineTo(19.5, y + dir * 3.5);
	t.endFill();
	t.beginFill(c, 100);
	t.moveTo(26, y - dir * 4.5);
	t.lineTo(30.5, y + dir * 2.3);
	t.lineTo(21.5, y + dir * 2.3);
	t.endFill();
}

// 3.1: this icon's own colours, best to worst; on false goes back to the scheme's.
function setIconColors(i, on, c0, c1, c2, c3, c4, c5)
{
	var o = icons[i];
	o.colors = on ? [c0, c1, c2, c3, c4, c5] : undefined;
	drawMeter(i);
	applyTint(i);
	drawPips(i);
	if (o.trend != 0 && o.trend != undefined)
	{
		setTrend(i, o.trend);
	}
}

// 3.1 (PreeminentMethEffigy): fade one icon to alphaPct of its opacity over ms, while its value
// stands still; the dll sends 100 the moment it moves. pulseTick runs it.
function setIconFade(i, alphaPct, ms)
{
	var o = icons[i];
	var now = o.fadeNow == undefined ? 100 : o.fadeNow;
	o.fade = {from: now, to: alphaPct, start: getTimer(), ms: ms};
	if (ms <= 0)
	{
		o.fadeNow = alphaPct;
		o.fade = undefined;
		o.clip._alpha = (o.baseAlpha == undefined ? 100 : o.baseAlpha) * alphaPct / 100;
	}
}

function iconFadeTick(i, now)
{
	var o = icons[i];
	if (o.fade == undefined)
	{
		return;
	}
	var f = Math.min(1, (now - o.fade.start) / o.fade.ms);
	o.fadeNow = o.fade.from + (o.fade.to - o.fade.from) * f;
	o.clip._alpha = (o.baseAlpha == undefined ? 100 : o.baseAlpha) * o.fadeNow / 100;
	if (f >= 1)
	{
		o.fade = undefined;
	}
}

function flashTick(i, now)
{
	var o = icons[i];
	if (o.flashAt == undefined)
	{
		return;
	}
	var t = (now - o.flashAt) / FLASH_MS;
	if (t >= 1)
	{
		o.flashAt = undefined;
		applyTint(i);
		return;
	}
	var boost = (o.flashPeak == undefined ? FLASH_BRIGHT : o.flashPeak) * (1 - t);
	multiply(o.clip.art, artColor(o), boost);
	multiply(o.clip.art2, iconColor(o), boost);
}

// Every frame: an icon at its worst stage fades its glyph and meter down and back
// up once every PULSE_MS, so the need that most wants seeing catches the eye.
// Every other icon is held at full strength, which also undoes the fade the moment
// a need gets better or the pulse is switched off. The frame picture stays put.
function pulseTick()
{
	var now = getTimer();
	pinnedTick(now);
	if (fade.ms > 0)
	{
		var f = Math.min(1, (now - fade.start) / fade.ms);
		needs._alpha = fade.from + (fade.to - fade.from) * f;
		if (f >= 1)
		{
			fade.ms = 0;
		}
	}
	var phase = (now % PULSE_MS) / PULSE_MS;
	var low = 100 - PULSE_DEPTH * (0.5 - 0.5 * Math.cos(phase * Math.PI * 2));
	for (var i = 0; i < ICON_COUNT; i++)
	{
		var o = icons[i];
		var a = style.pulse && o.stage >= 5 ? low : 100;
		o.clip.art._alpha = a;
		o.clip.art2._alpha = a;
		o.clip.meter._alpha = a;
		flashTick(i, now);
		calloutTick(i, now);
		iconFadeTick(i, now);
	}
}

// 3.0 Hold to peek (Tom, TEST31: the stage names under the icons ran into each other): a list
// beside the widget, one line per icon in its stage colour. lines: "text|stage" items split by
// newlines, "" to hide it. It sits above the icons, or below them when there is no room above.
function setPeek(lines)
{
	var items = lines == "" || lines == undefined ? [] : lines.split("\n");
	var w = 0;
	for (var n = 0; n < PEEK_MAX; n++)
	{
		var t = peek["line" + n];
		if (n < items.length)
		{
			var bar = items[n].lastIndexOf("|");
			t.text = items[n].substr(0, bar);
			t.textColor = stageColor(Number(items[n].substr(bar + 1)));
			t._visible = true;
			if (t.textWidth > w)
			{
				w = t.textWidth;
			}
		}
		else
		{
			t.text = "";
			t._visible = false;
		}
	}
	peek.clear();
	peek._visible = items.length > 0;
	if (items.length == 0)
	{
		return;
	}
	var minX = 100000;
	var minY = 100000;
	var maxY = -100000;
	for (var i = 0; i < ICON_COUNT; i++)
	{
		var c = icons[i].clip;
		if (c._visible)
		{
			var half = 32 * c._xscale / 100;
			minX = Math.min(minX, c._x - half);
			minY = Math.min(minY, c._y - half);
			maxY = Math.max(maxY, c._y + half);
		}
	}
	var a = visibleArea();
	if (minX > 99999)
	{
		minX = a.x + 20;
		minY = a.y + a.h / 2;
		maxY = minY;
	}
	var h = items.length * PEEK_LINE;
	var top = minY - h - 18;
	if (top < a.y + 6)
	{
		top = maxY + 22;
	}
	var left = Math.max(a.x + 6, Math.min(minX, a.x + a.w - w - 18));
	peek.beginFill(0x000000, 62);
	peek.moveTo(left - 8, top - 5);
	peek.lineTo(left + w + 12, top - 5);
	peek.lineTo(left + w + 12, top + h + 5);
	peek.lineTo(left - 8, top + h + 5);
	peek.lineTo(left - 8, top - 5);
	peek.endFill();
	for (var k = 0; k < items.length; k++)
	{
		peek["line" + k]._x = left - 2;
		peek["line" + k]._y = top + k * PEEK_LINE - 2;
	}
}

// Scaleform keeps its extensions (Stage.visibleRect among them) off in each movie
// until that movie asks. Vanilla menus ask in their own first frame; this movie
// is loaded on its own, so it has to ask too, or every layout assumes 16:9.
_global.gfxExtensions = true;

var BASE_W = 1280;
var BASE_H = 720;
var areaLogged = "";
// The ten built-in needs, then 64 extra slots (Needs::kCount in the dll is 74 too).
var ICON_NAMES = ["hunger", "cold", "fatigue", "stress", "dirt", "encumbrance", "thirst", "wetness", "vitality", "disease"];
for (var extraSlot = 0; extraSlot < 64; extraSlot++)
{
	ICON_NAMES.push("");
}
var ICON_COUNT = ICON_NAMES.length;
var ART_PATHS = ["icons/", "NeedsWidget/icons/", "Interface/NeedsWidget/icons/"];
var ART_CANVAS = 64;
var PULSE_MS = 1600;
var PULSE_DEPTH = 55;

// Until NeedsWidget.dll sends the real style. frame stays undefined so the first
// setStyle loads the frames.
var style = {look: "ring", frame: undefined, artSize: 42, artY: 0, ringRadius: 27.5, ringWidth: 1.8, barLeft: -16.2, barTop: 21.8, barLength: 32.4, barHeight: 0.8, labelY: 31, tintArt: true, pulse: true};
var stageColors = [0xECE9E2, 0xE8DDB0, 0xE8C870, 0xE8A060, 0xD9503F, 0xFF2E1F];
var artDone = 0;
var frameDone = 0;
var shape = {kind: "", w: 0, by: "", alpha: 100, glyph: -1, tintFrame: false, nums: [], parts: [], length: 0, top: 0, bottom: 0};

var LABEL_SIZE = 16;
var FLASH_MS = 700;
var FLASH_BRIGHT = 180;  // colour offset added at the start of a flash, out of 255
var FLASH_SOFT = 90;     // 3.0 Flash when better
var pipsOn = false;
var pipsY = 30;
var fade = {from: 100, to: 100, start: 0, ms: 0};
var LABEL_X = -120;  // wide enough for a stage name like Severely Dehydrated
var LABEL_W = 240;
var LABEL_H = 24;
var numberStyle = {size: 100, tint: false, dx: 0, edge: true, left: LABEL_X};
// Where the dark edge's copies sit, in units of a sixteenth of the text's size.
var EDGE_X = [-0.8, 0.8, 0, 0, -0.6, 0.6, -0.6, 0.6];
var EDGE_Y = [0, 0, -0.8, 0.8, -0.6, -0.6, 0.6, 0.6];
var labelFormat = new TextFormat();
labelFormat.font = "$EverywhereMediumFont";
labelFormat.size = LABEL_SIZE;
labelFormat.color = 0xFFFFFF;
labelFormat.align = "center";
var callFormat = new TextFormat();
callFormat.font = "$EverywhereMediumFont";
callFormat.size = 15;
callFormat.color = 0xFFFFFF;
callFormat.align = "left";

var needs = this.createEmptyMovieClip("needs", 10);
var icons = [];
for (var n = 0; n < ICON_COUNT; n++)
{
	var clip = needs.createEmptyMovieClip("icon" + n, n + 1);
	clip.createEmptyMovieClip("meter", 2);
	clip.createEmptyMovieClip("art2", 11);
	clip.createEmptyMovieClip("art2Mask", 13);
	makeEdge(clip, 4, labelFormat, LABEL_W, LABEL_H);
	clip.edge._visible = false;
	clip.createEmptyMovieClip("pips", 14);
	clip.createEmptyMovieClip("trend", 15);
	clip.createTextField("label", 8, LABEL_X, 31, LABEL_W, LABEL_H);
	clip.label.embedFonts = true;
	clip.label.selectable = false;
	clip.label.setNewTextFormat(labelFormat);
	clip.label.text = "";
	clip.label._visible = false;
	clip._visible = false;
	icons.push({clip: clip, fraction: 0, stage: 0, source: undefined, frameSource: undefined, ndx: 0, ndy: 0, art2Name: undefined, trend: 0, flashPeak: undefined, callAt: undefined, callMs: 0});
	loadPicture(n, "art", 0);
}
var calls = needs.createEmptyMovieClip("calls", 99);
for (var q = 0; q < ICON_COUNT; q++)
{
	var cg = calls.createEmptyMovieClip("call" + q, q + 1);
	makeEdge(cg, 1, callFormat, 400, 24);
	cg.createTextField("label", 2, 0, 0, 400, 24);
	cg.label.embedFonts = true;
	cg.label.selectable = false;
	cg.label.setNewTextFormat(callFormat);
	cg.label.text = "";
	cg._visible = false;
}
var PEEK_MAX = 18;
var PEEK_LINE = 19;
var peek = needs.createEmptyMovieClip("peek", 100);
for (var p = 0; p < PEEK_MAX; p++)
{
	peek.createTextField("line" + p, p + 1, 0, 0, 900, PEEK_LINE + 6);
	var pl = peek["line" + p];
	pl.embedFonts = true;
	pl.selectable = false;
	pl.setNewTextFormat(callFormat);
	pl.text = "";
	pl._visible = false;
}
peek._visible = false;
needs._visible = false;

// 4.0 Pinned items (PinnedItems::kKinds in the dll is 14 too). Beside the needs, not inside them:
// hiding or fading the needs doesn't touch it.
var PIN_COUNT = 14;
var pinDone = 0;
var pinLook = {frame: "", artSize: 42, artY: 0, textX: 34, textY: 0, numberSize: 150, align: 2, alpha: 100};
var pinFade = {from: 0, to: 0, start: 0, ms: 0, now: 0};
var pinFormat = new TextFormat();
pinFormat.font = "$EverywhereMediumFont";
pinFormat.size = LABEL_SIZE;
pinFormat.color = 0xFFFFFF;
pinFormat.align = "right";
var pinned = this.createEmptyMovieClip("pinned", 9);
var pins = [];
for (var pk = 0; pk < PIN_COUNT; pk++)
{
	var pc = pinned.createEmptyMovieClip("pin" + pk, pk + 1);
	makeEdge(pc, 4, pinFormat, LABEL_W, LABEL_H);
	pc.createTextField("label", 8, 0, 0, LABEL_W, LABEL_H);
	pc.label.embedFonts = true;
	pc.label.selectable = false;
	pc.label.setNewTextFormat(pinFormat);
	pc.label.text = "";
	pc._visible = false;
	pins.push({clip: pc, art: "", source: undefined, color: 0xFFFFFF, text: "", textColor: 0xFFFFFF, alpha: 100});
}
pinned._visible = false;
needs.onEnterFrame = pulseTick;
