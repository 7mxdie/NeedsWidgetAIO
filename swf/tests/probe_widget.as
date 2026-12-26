// Ruffle probe for widget.swf (TEST10). Loads it the way Skyrim will (as a whole
// movie), lets it load its pictures, drives the same functions NeedsWidget.dll
// calls, and traces what happened. build_widget.py --probe lays the pictures out
// (eight glyphs in icons/, dirt only in NeedsWidget/icons/, encumbrance missing)
// and compares these lines against the values it expects.
// Ruffle does not validate Scaleform-only behaviour (visibleRect, $Everywhere
// fonts, how Skyrim resolves paths), so this catches AS2 logic, loading and
// drawing mistakes, not engine ones.
//
// Functions first: FFDec's compiler does not hoist them.

// The dark edge's copies (3.2): how many are behind the number, whether every one is about 0.8 of a
// sixteenth of the text's size from it (seen in game: further out leaves gaps, closer leaves sides bare), and whether they balance out.
function ringOf(c, k)
{
	var n = 0;
	var close = 0;
	var sx = 0;
	var sy = 0;
	while (c.edge["t" + n] != undefined)
	{
		var t = c.edge["t" + n];
		var d = Math.sqrt(t._x * t._x + t._y * t._y) / k;
		if (d > 0.7 && d < 0.95)
		{
			close++;
		}
		sx += t._x;
		sy += t._y;
		n++;
	}
	return "copies=" + n + " close=" + close + " even=" + (Math.abs(sx) < 0.11 && Math.abs(sy) < 0.11) + " behind=" + (c.edge.getDepth() < c.label.getDepth());
}

function r2(v)
{
	return Math.round(v * 100) / 100;
}

function bounds(mc)
{
	var b = mc.getBounds(mc);
	return r2(b.xMin) + "," + r2(b.yMin) + "," + r2(b.xMax) + "," + r2(b.yMax);
}

function tintOf(mc)
{
	var t = new Color(mc).getTransform();
	return Math.round(t.ra) + "," + Math.round(t.ga) + "," + Math.round(t.ba);
}

// Calls then() once test() is true, or after 150 frames whatever happens, so a
// load that never finishes shows up as a wrong line rather than a hang.
function waitFor(test, then)
{
	var frames = 0;
	poll.onEnterFrame = function()
	{
		frames++;
		if (test() || frames > 150)
		{
			delete this.onEnterFrame;
			then();
		}
	};
}

// Runs perFrame() on each of the next n frames, then then(). (Not "each": FFDec reads that as for each.)
function everyFrame(n, perFrame, then)
{
	var frames = 0;
	poll.onEnterFrame = function()
	{
		frames++;
		perFrame();
		if (frames >= n)
		{
			delete this.onEnterFrame;
			then();
		}
	};
}

function styleArgs(look, frame, artSize, artY, labelY, tint, pulse)
{
	w.setStyle(look, frame, artSize, artY, 27.5, 1.8, -16.2, 21.8, 32.4, 0.8, labelY, tint, 0xFFFFFF, 0xFFFFFF, 0xFFFFFF, 0xFF6633, 0xFF9966, 0xCC3300, pulse);
}

function stepArt()
{
	for (var i = 0; i < w.icons.length; i++)
	{
		var o = w.icons[i];
		// An empty extra slot loads nothing; its empty clip's bounds mean nothing.
		trace("NWPROBE art " + i + " " + o.source + (o.source == "none" ? "" : " bounds=" + bounds(o.clip.art)));
	}
	styleArgs("ring", "frame_ring", 36, 0, 31, true, true);
	waitFor(function()
	{
		return w.frameDone >= w.icons.length;
	}, stepRing);
}

function stepRing()
{
	var o = w.icons[0];
	var c = o.clip;
	trace("NWPROBE frame ring " + w.frameDone + " " + o.frameSource + " bounds=" + bounds(c.frame) + " x=" + c.frame._x + " y=" + c.frame._y);
	w.setShown(true);
	w.setLayout(0, 50, 50, 150, 80, true);
	trace("NWPROBE layout x=" + c._x + " y=" + c._y + " xs=" + c._xscale + " a=" + Math.round(c._alpha) + " label=" + c.label._visible + " labelY=" + c.label._y);
	trace("NWPROBE place xs=" + c.art._xscale + " x=" + c.art._x + " y=" + c.art._y);
	w.setIcon(0, true, 0.5, 3, "50%");
	trace("NWPROBE half visible=" + c._visible + " text=" + c.label.text + " meter=" + bounds(c.meter) + " tint=" + tintOf(c.art));
	w.setIcon(0, true, 0.25, 5, "25%");
	trace("NWPROBE quarter meter=" + bounds(c.meter) + " tint=" + tintOf(c.art));
	// Stage 5 with the pulse on: over 2 seconds (more than one 1.6 s cycle) the
	// glyph must dip well down and come back up, with the meter in step and the
	// frame picture left alone.
	var low = 100;
	var high = 0;
	var inStep = true;
	var frameStill = true;
	everyFrame(60, function()
	{
		var a = c.art._alpha;
		low = Math.min(low, a);
		high = Math.max(high, a);
		inStep = inStep && Math.abs(c.meter._alpha - a) < 1;
		frameStill = frameStill && c.frame._alpha == 100;
	}, function()
	{
		trace("NWPROBE pulse dips=" + (low < 60) + " peaks=" + (high > 95) + " meterInStep=" + inStep + " frameStill=" + frameStill);
		stepEmpty();
	});
}

function stepEmpty()
{
	var c = w.icons[0].clip;
	w.setIcon(0, true, 0, 0, "0%");
	// Once the need gets better, the fade must be gone by the next frame.
	everyFrame(2, function()
	{
	}, function()
	{
		trace("NWPROBE empty meterW=" + c.meter._width + " tint=" + tintOf(c.art) + " a=" + Math.round(c.art._alpha));
		styleArgs("bar", "frame_bar", 38, -4, 25, true, false);
		waitFor(function()
		{
			return w.frameDone >= 2 * w.icons.length;
		}, stepBar);
	});
}

function stepBar()
{
	var o = w.icons[0];
	var c = o.clip;
	trace("NWPROBE frame bar " + w.frameDone + " " + o.frameSource + " bounds=" + bounds(c.frame));
	w.setIcon(0, true, 0.5, 3, "50%");
	trace("NWPROBE bar meter=" + bounds(c.meter) + " place xs=" + c.art._xscale + " x=" + c.art._x + " y=" + c.art._y + " labelY=" + c.label._y);
	// Stage 5 with the pulse switched off: the glyph must stay at full strength.
	w.setIcon(0, true, 0.5, 5, "50%");
	var low = 100;
	everyFrame(60, function()
	{
		low = Math.min(low, c.art._alpha);
	}, function()
	{
		trace("NWPROBE nopulse min=" + Math.round(low));
		stepIcon();
	});
}

function stepIcon()
{
	var o = w.icons[0];
	var c = o.clip;
	styleArgs("icon", "", 36, 0, 31, false, false);
	w.setIcon(0, true, 0.75, 4, "75%");
	trace("NWPROBE icon frames=" + w.frameDone + " frame=" + o.frameSource + " frameW=" + c.frame._width + " meterW=" + c.meter._width + " tint=" + tintOf(c.art));
	// Numbers twice the size, coloured like the icon (stage 4 here), nudged right;
	// then back to plain white at the normal size.
	w.setNumbers(200, true, 10);
	trace("NWPROBE numbers x=" + c.label._x + " w=" + c.label._width + " size=" + c.label.getTextFormat().size + " color=" + c.label.textColor.toString(16));
	// The dark edge (2.3.0): black copies behind, nudged by the text's scale; off hides them.
	trace("NWPROBE edge x=" + c.edge._x + " dy=" + (c.edge._y - c.label._y) + " text=" + c.edge.t7.text + " color=" + c.edge.t7.textColor.toString(16) + " on=" + c.edge._visible + " " + ringOf(c, 2));
	w.setNumbers(200, true, 10, false);
	trace("NWPROBE edgeoff on=" + c.edge._visible);
	// Lined up for a column (2.4.0): starts at the icon + dx, or ends there.
	w.setNumbers(100, false, 40, true, 1);
	trace("NWPROBE alignleft x=" + c.label._x + " align=" + c.label.getTextFormat().align + " edge=" + c.edge.t0.getTextFormat().align);
	w.setNumbers(100, false, -40, true, 2);
	trace("NWPROBE alignright x=" + c.label._x + " align=" + c.label.getTextFormat().align);
	w.setNumbers(100, false, 0);
	trace("NWPROBE plain x=" + c.label._x + " w=" + c.label._width + " size=" + c.label.getTextFormat().size + " color=" + c.label.textColor.toString(16));
	// One icon's own number nudge (2.9.0): on top of setNumbers' place and setStyle's labelY.
	w.setLayout(0, 50, 50, 100, 100, true, 0, 0, 30, -12);
	trace("NWPROBE numbernudge x=" + c.label._x + " y=" + c.label._y + " edge=" + (c.edge._x - c.label._x));
	w.setLayout(0, 50, 50, 100, 100, true);
	trace("NWPROBE numbernudge reset x=" + c.label._x + " y=" + c.label._y);
	// The Fill look (2.9.0): half full fills the bottom half of the inside of the ring.
	styleArgs("fill", "frame_ring", 42, 0, 31, true, false);
	w.setIcon(0, true, 0.5, 3, "50%");
	trace("NWPROBE fill half w=" + Math.round(c.meter._width) + " h=" + Math.round(c.meter._height) + " top=" + Math.round(c.meter.getBounds(c).yMin));
	w.setIcon(0, true, 1, 3, "100%");
	trace("NWPROBE fill full w=" + Math.round(c.meter._width) + " h=" + Math.round(c.meter._height));
	styleArgs("icon", "", 36, 0, 31, false, false);
	w.setIcon(0, true, 0.75, 4, "75%");
	w.setLayout(1, 0, 100, 100, 100, false);
	var c1 = w.icons[1].clip;
	trace("NWPROBE corner x=" + c1._x + " y=" + c1._y);
	// A row or column step: the dll's offset is added after the percent position.
	w.setLayout(1, 50, 50, 100, 100, false, -51.5, 25);
	trace("NWPROBE offset x=" + c1._x + " y=" + c1._y);
	w.setIcon(0, false, 0.5, 3, "50%");
	// The drag screen's handles (2.4.1): only icons showing, as shares of the screen.
	w.setIcon(1, true, 0.5, 3, "50%");
	trace("NWPROBE spots " + w.spots());
	w.setIcon(1, false, 0.5, 3, "50%");
	w.setShown(false);
	trace("NWPROBE hidden icon=" + c._visible + " shown=" + w.needs._visible);
	trace("NWPROBE spots hidden=[" + w.spots() + "]");
	stepFx();
}

// TEST10: fading the whole widget, and the flash on an icon whose need got worse.
function stepFx()
{
	var c = w.icons[0].clip;
	w.setFade(0, 0);
	trace("NWPROBE fade out a=" + Math.round(w.needs._alpha));
	w.setFade(100, 100);
	everyFrame(20, function()
	{
	}, function()
	{
		trace("NWPROBE fade in a=" + Math.round(w.needs._alpha));
		w.flash(0);
		var peak = 0;
		everyFrame(3, function()
		{
			peak = Math.max(peak, new Color(c.art).getTransform().rb);
		}, function()
		{
			trace("NWPROBE flash bright=" + (peak > 50));
			everyFrame(40, function()
			{
			}, function()
			{
				trace("NWPROBE flash over rb=" + Math.round(new Color(c.art).getTransform().rb));
				stepExtra();
			});
		});
	});
}

// 3.0 icon styles: setShape then setStyle "shape". Each meter kind draws the share it should,
// a style's fixed glyph colour and a tinted frame (Signal) take, and Hollow's second glyph
// fills from the bottom. Colours with whole percentages, as above.
function shapeStyle(kind, width, geometry, by, alpha, glyph, tintFrame, frame)
{
	w.setShape(kind, width, geometry, by, alpha, glyph, tintFrame);
	styleArgs("shape", frame, 36, 0, 31, true, false);
}

function meterBox(c)
{
	var b = c.meter.getBounds(c);
	return Math.round(b.xMin) + "," + Math.round(b.yMin) + "," + Math.round(b.xMax) + "," + Math.round(b.yMax);
}

// 3.0 extras: stage pips, the trend arrow, the stage callout, the soft flash.
// 3.2 Pinned items: five kinds in a row growing left from 96.6, 80, as the dll sends them.
function pinSpot(x, y, wide, high)
{
	w.visibleArea = function()
	{
		return {x: x, y: y, w: wide, h: high, via: "probe"};
	};
	w.setPinnedLook(96.6, 80, 55, 80, "frame_ring", 42, 0, 34, 10, 150, 2, "");
	var s = w.spots().split(";")[0].split(",");
	trace("NWPROBE pinned " + wide + "x" + high + " id=" + s[0] + " left=" + r2((s[1] - s[3]) * 100) + " right=" + r2((Number(s[1]) + Number(s[3])) * 100) + " y=" + r2(s[2] * 100) + " wide=" + Math.round(s[3] * 2 * wide));
}

function stepPinned()
{
	w.setShown(false);
	trace("NWPROBE pinned before on=" + w.pinned._visible + " spots=[" + w.spots() + "]");
	var arts = ["hunger", "cold", "fatigue", "stress", "thirst"];
	w.setPinnedLook(96.6, 80, 55, 80, "frame_ring", 42, 0, 34, 10, 150, 2, "");
	for (var k = 0; k < 5; k++)
	{
		w.setPinnedItem(k, true, arts[k], 0xFF6633, (k - 4) * 71.68, 0, String(k * 7), 0x336699, k == 0 ? 40 : 100);
	}
	w.setPinnedItem(5, false, "wetness", 0xFFFFFF, 0, 0, "9", 0xFFFFFF, 100);
	w.setPinnedFade(100, 0);
	waitFor(function()
	{
		return w.pinDone >= 5;
	}, function()
	{
		var c = w.pins[1].clip;
		trace("NWPROBE pinned on=" + w.pinned._visible + " needs=" + w.needs._visible + " alpha=" + Math.round(w.pinned._alpha) + " loads=" + w.pinDone);
		trace("NWPROBE pinned picture " + w.pins[1].source + " tint=" + tintOf(c.art) + " text=" + c.label.text + " color=" + c.label.textColor.toString(16) + " edge=" + c.edge.t0.textColor + " " + ringOf(c, 1.5));
		trace("NWPROBE pinned none dim=" + Math.round(w.pins[0].clip.art._alpha) + "," + Math.round(w.pins[0].clip.frame._alpha) + " other=" + Math.round(c.art._alpha) + " text=" + w.pins[0].clip.label.text);
		trace("NWPROBE pinned unused on=" + w.pins[5].clip._visible + " art=[" + w.pins[5].art + "]");
		var before = w.pinDone;
		w.setPinnedItem(1, true, "cold", 0xFF6633, -215.04, 0, "3", 0xFF6633, 100);
		trace("NWPROBE pinned count text=" + c.label.text + " color=" + c.label.textColor.toString(16) + " tint=" + tintOf(c.art) + " reload=" + (w.pins[1].source == undefined));
		pinSpot(0, 0, 1280, 720);
		pinSpot(0, -40, 1280, 800);
		pinSpot(-213, 0, 1707, 720);
		pinSpot(-640, 0, 2560, 720);
		w.setPinnedFade(0, 100);
		everyFrame(30, function()
		{
		}, function()
		{
			trace("NWPROBE pinned faded on=" + w.pinned._visible + " loads=" + (w.pinDone - before));
			trace("NWPROBE done");
		});
	});
}

function stepExtras3()
{
	var c = w.icons[0].clip;
	styleArgs("ring", "frame_ring", 36, 0, 31, true, false);
	w.setPips(true, 30);
	w.setIcon(0, true, 0.5, 2, "");
	trace("NWPROBE pips box=" + bounds(c.pips) + " lit=" + tintOf(c.pips));
	w.setPips(false, 30);
	trace("NWPROBE pips off w=" + Math.round(c.pips._width));
	w.setTrend(0, 1);
	trace("NWPROBE trend worse box=" + bounds(c.trend));
	w.setTrend(0, -1);
	trace("NWPROBE trend better box=" + bounds(c.trend));
	w.setTrend(0, 0);
	trace("NWPROBE trend none w=" + Math.round(c.trend._width));
	w.callout(0, "Famished", 600, false);
	var cg = w.calls.call0;
	trace("NWPROBE callout on=" + cg._visible + " text=" + cg.label.text + " color=" + cg.label.textColor.toString(16) + " edge=" + cg.edge.t0.textColor.toString(16) + " above=" + (cg._y < c._y) + " top=" + (cg.getDepth() > c.getDepth() || cg._parent.getDepth() > c.getDepth()));
	w.setPeek("Hunger: Peckish|1\nCold: Warm|0");
	trace("NWPROBE peek on=" + w.peek._visible + " lines=" + w.peek.line0.text + "/" + w.peek.line1.text + " third=" + w.peek.line2._visible + " box=" + (w.peek._width > 40));
	w.setPeek("");
	trace("NWPROBE peek off=" + w.peek._visible + " first=" + w.peek.line0._visible);
	// 3.1: an icon's own colours (stage 2 here), then back to the scheme's.
	w.setIconColors(0, true, 0x000000, 0x000000, 0x336699, 0x000000, 0x000000, 0x000000);
	trace("NWPROBE own colours art=" + tintOf(c.art) + " other=" + tintOf(w.icons[1].clip.art));
	w.setIconColors(0, false, 0, 0, 0, 0, 0, 0);
	trace("NWPROBE own colours off art=" + tintOf(c.art));
	// 3.1: one icon's fade, on top of its own opacity, kept when the layout is sent again.
	w.setLayout(0, 50, 50, 100, 80, false);
	w.setIconFade(0, 25, 0);
	var faded = Math.round(c._alpha);
	w.setLayout(0, 50, 50, 100, 100, false);
	var rebased = Math.round(c._alpha);
	w.setIconFade(0, 100, 0);
	trace("NWPROBE icon fade alpha=" + faded + " rebased=" + rebased + " back=" + Math.round(c._alpha));
	w.setIconFade(0, 50, 100);
	w.flash(0, 1);
	var peak = 0;
	everyFrame(3, function()
	{
		peak = Math.max(peak, new Color(c.art).getTransform().rb);
	}, function()
	{
		trace("NWPROBE flash soft peak=" + (peak > 40 && peak <= 90));
		everyFrame(40, function()
		{
		}, function()
		{
			trace("NWPROBE callout over on=" + cg._visible);
			trace("NWPROBE icon fade timed alpha=" + Math.round(c._alpha));
			stepPinned();
		});
	});
}

function stepShapes()
{
	var c = w.icons[0].clip;
	w.setLayout(0, 50, 50, 100, 100, false);
	shapeStyle("trace", 2, "0,-10 10,-10 10,0", "", 100, 0x336699, false, "frame_nordic_shield");
	w.setIcon(0, true, 0.5, 3, "");
	trace("NWPROBE shape trace half=" + meterBox(c) + " art=" + tintOf(c.art));
	w.setIcon(0, true, 1, 3, "");
	trace("NWPROBE shape trace full=" + meterBox(c));
	waitFor(function()
	{
		return w.icons[0].frameSource == "icons/";
	}, function()
	{
		trace("NWPROBE shape frame " + w.icons[0].frameSource + " w=" + Math.round(c.frame._width) + " tint=" + tintOf(c.frame));
		shapeStyle("none", 0, "", "", 100, 0x336699, true, "frame_signal");
		w.icons[0].frameSource = undefined;
		waitFor(function()
		{
			return w.icons[0].frameSource == "icons/";
		}, function()
		{
			w.setIcon(0, true, 0.5, 3, "");
			trace("NWPROBE shape signal frame=" + tintOf(c.frame) + " meterW=" + Math.round(c.meter._width));
			shapeStyle("steps", 2, "0,0 4,0|0,4 4,4|0,8 4,8|0,12 4,12|0,16 4,16", "stage", 100, -1, false, "");
			w.setIcon(0, true, 0, 3, "");
			trace("NWPROBE shape steps stage3=" + meterBox(c) + " art=" + tintOf(c.art));
			shapeStyle("steps", 0, "0,0 4,0 4,2|0,4 4,4 4,6|0,8 4,8 4,10|0,12 4,12 4,14|0,16 4,16 4,18", "share", 100, -1, false, "");
			w.setIcon(0, true, 0.4, 1, "");
			trace("NWPROBE shape steps share=" + meterBox(c));
			shapeStyle("ring", 2, "0,-6,19,0", "", 100, -1, false, "");
			w.setIcon(0, true, 1, 1, "");
			trace("NWPROBE shape ring y=" + c.meter._y + " box=" + meterBox(c));
			shapeStyle("bar", 2, "-10,20,20,2", "centre", 100, -1, false, "");
			w.setIcon(0, true, 0.5, 1, "");
			trace("NWPROBE shape bar centre=" + meterBox(c));
			shapeStyle("level", 0, "-10,-10 10,-10 10,10 -10,10", "", 55, -1, false, "");
			w.setIcon(0, true, 0.5, 1, "");
			trace("NWPROBE shape level=" + meterBox(c) + " mask=" + (c.meterMask._width > 0));
			shapeStyle("glyph", 0, "", "", 100, 0x333333, false, "");
			waitFor(function()
			{
				return c.art2._width > 0;
			}, function()
			{
				w.setIcon(0, true, 0.5, 4, "");
				var m = c.art2Mask.getBounds(c);
				trace("NWPROBE shape hollow art2=" + c.art2._visible + " top=" + Math.round(m.yMin) + " art=" + tintOf(c.art) + " fill=" + tintOf(c.art2)
					+ " others=" + (w.icons[1].clip.art2._width > 0));
				w.setIcon(0, true, 0, 4, "");
				trace("NWPROBE shape hollow empty art2=" + c.art2._visible);
				shapeStyle("level", 0, "-10,-10 10,-10 10,10 -10,10", "", 55, -1, false, "");
				styleArgs("ring", "frame_ring", 36, 0, 31, true, true);
				w.setIcon(0, true, 1, 4, "");
				trace("NWPROBE shape back art2=" + c.art2._visible + " unmasked=" + (c.meter._width > 50) + " art=" + tintOf(c.art));
				stepExtras3();
			});
		});
	});
}

// Extra icons: the dll names an addon's picture for an empty slot with setArt.
// The same name a second time must not load it again.
function stepExtra()
{
	var before = w.artDone;
	w.setArt(10, "cold");
	waitFor(function()
	{
		return w.artDone > before;
	}, function()
	{
		var o = w.icons[10];
		trace("NWPROBE extra art 10 " + o.source + " bounds=" + bounds(o.clip.art));
		w.setArt(10, "cold");
		// Loads finish frames later, so give a second one time to show up.
		everyFrame(30, function()
		{
		}, function()
		{
			trace("NWPROBE extra again loads=" + (w.artDone - before));
			stepShapes();
		});
	});
}

var w;
var host = this.createEmptyMovieClip("host", 1);
var poll = this.createEmptyMovieClip("poll", 2);
var mcl = new MovieClipLoader();
var listener = {};
listener.onLoadInit = function(target)
{
	w = target;
	trace("NWPROBE start shown=" + w.needs._visible + " icons=" + w.icons.length + " ext=" + _global.gfxExtensions);
	waitFor(function()
	{
		return w.artDone >= w.icons.length;
	}, stepArt);
};
mcl.addListener(listener);
mcl.loadClip("widget.swf", host);
