// pal256.js - Jake Stewart's 256 color pallet optimizer
// Created: Sun Nov  8 10:50:59 AM EST 2026

// Copyright © 2026 Jeff Jahr <malakai@jeffrika.com>
//
// This file is part of LociTerm - Last Outpost Client Implementation Terminal
//
// LociTerm is free software: you can redistribute it and/or modify it under
// the terms of the GNU Lesser General Public License as published by the Free
// Software Foundation, either version 3 of the License, or (at your option)
// any later version.
//
// LociTerm is distributed in the hope that it will be useful, but WITHOUT ANY
// WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS
// FOR A PARTICULAR PURPOSE.  See the GNU Lesser General Public License for
// more details.
//
// You should have received a copy of the GNU Lesser General Public License
// along with LociTerm.  If not, see <https://www.gnu.org/licenses/>.

// This is a port of Jake Stewart's 256 color palette maker, as found at
// https://github.com/jake-stewart/color256 .  His code is labeled: "All code
// in this repository is public domain. Use it, modify it, sell it. You do not
// need to credit me in any way."  With all respect, I don't agree with him on
// that last part.  Credit should go where credit is due.  Thanks, Jake, for
// the great idea and the original python implementation!
//
// See https://en.wikipedia.org/wiki/SRGB for info on conversion formulas for
// sRGB gamma function.
// See https://en.wikipedia.org/wiki/CIELAB_color_space#Forward_transformation
// for LAB transforms.

// -jsj Sun Nov  8 10:52:15 AM EST 2026

// some unexposed global prefs.
const use_oklab = true;
const use_jakes_greyscale = false;

// This code uses a browser trick to translate a css color into an rgb or rgba
// color string.  It pastes a throwaway div into the dom, sets the named
// colorString on it, then uses getComputedStyle to obtain the translation.
function cssColorToRGBAarray(colorString) {

	// paste throwaway div into the dom with the requested color.
	const div = document.createElement('div');
	div.style.color = colorString;
	document.body.appendChild(div);

	const cscolor = window.getComputedStyle(div).color;
	document.body.removeChild(div);
	
	// The browser should have returned an rgb() or rgba() string.
	let params;
	if(cscolor.startsWith("rgb")) {
		// yoink out the comma seperated paramters into an array.
		params = cscolor.match(/\((.*)\)/)[1].split(",");
		if(params.length == 3) {
			params[3] = 1.0;
		}
	} else {
		// if browser didn't return an rgb() string, return #00000000
		params = Array(4).fill(0);
	}
	// convert the params string values into an rgba array.
	const rgba = params.map( x => {return(Number(x))} );
	rgba[3] = Math.round((rgba[3]*255));

	// returned format is four element array, all 0-255.
	return(rgba);
}

// srgba to css hex color #rrggbbaa
function rgbaArrayToHexcolor(rgba) {
	
	let color = "#";
	color += rgba[0].toString(16).toUpperCase().padStart(2, '0');
	color += rgba[1].toString(16).toUpperCase().padStart(2, '0');
	color += rgba[2].toString(16).toUpperCase().padStart(2, '0');
	color += rgba[3].toString(16).toUpperCase().padStart(2, '0');
	return(color);

}

// applies the standard gamma function and converts 0-0xFF to 0-1.0
function srgbChToLin(channel) {
	const gamma = 2.4;
	const c = channel/255.0;  // convert to float
	return ((c <= 0.04045)? (c / 12.92) : (Math.pow((c + 0.055) / 1.055, gamma)));
}

// applies inverse standard gamma function and converts 0-1.0 to 0-0xFF
function linToSrgbCh(channel) {
	const gamma = 2.4;
	const c = (channel <= 0.0031308)? (12.92 * channel) : (1.055 * Math.pow(channel, 1 / gamma) - 0.055);
	// clip it back to 0-255 for RGBA
	return (Math.max(0, Math.min(255, Math.round(c * 255))));
}

// convert standard rgba to linear to cie xyza.  (see the wikipedia page for
// info on constants.)
function rgbaToXyza([r, g, b, a]) {

	const Rl = srgbChToLin(r);
	const Gl = srgbChToLin(g);
	const Bl = srgbChToLin(b);

	const x = Rl * 0.4124564 + Gl * 0.3575761 + Bl * 0.1804375;
	const y = Rl * 0.2126729 + Gl * 0.7151522 + Bl * 0.0721750;
	const z = Rl * 0.0193339 + Gl * 0.1191920 + Bl * 0.9503041;

	return ([x, y, z, a/255]);
}

// convert xyza to cie lab (preserving alpha channel).  See:
// https://en.wikipedia.org/wiki/CIELAB_color_space#Forward_transformation
function xyzaToLaba([x, y, z, a]) {

	// scale to D65 Standard White Point reference (see wikipedia)  And don't
	// scale the alpha channel.
	const wp =[0.95047, 1.00000, 1.08883];
	const wpscale = ((t) => (t > 0.008856) ? (Math.pow(t, 1 / 3)) : (7.787 * t + 16 / 116));

	const fx = wpscale(x / wp[0]);
	const fy = wpscale(y / wp[1]);
	const fz = wpscale(z / wp[2]);

	// transform to labA
	const l = 116 * fy - 16;
	const la = 500 * (fx - fy);
	const b = 200 * (fy - fz);
	return[l, la, b, a];
}


// convert cie lab to xyza (preserving alpha channel).
function labaToXyza([l, la, b, a]) {

	// same whitepoint as above.
	const wp = [0.95047, 1.00000, 1.08883];
	const y = (l + 16) / 116;
	const x = la / 500 + y;
	const z = y - b / 200;

	const wpscale = (t) => 
		(Math.pow(t, 3) > 0.008856) ? (Math.pow(t, 3)) : ((t - 16 / 116) / 7.787);

	return [wpscale(x) * wp[0], wpscale(y) * wp[1], wpscale(z) * wp[2],a];
}

// convert from cie xyza to sRGBA. (not to linear rgba!)
function xyzaToRgba([x, y, z, a]) {
	const rS = linToSrgbCh(x * 3.2404542 + y * -1.5371385 + z * -0.4985314);
	const gS = linToSrgbCh(x * -0.9692660 + y * 1.8760108 + z * 0.0415560);
	const bS = linToSrgbCh(x * 0.0556434 + y * -0.2040259 + z * 1.0572252)
	const aS = Math.max(0, Math.min(255, Math.round(a * 255)));

	return ([rS,gS,bS,aS]);
}

function rgbaToLaba(rgba) {
	if(use_oklab == true) {
		return(rgbaToOklaba(rgba));
	}
	return( xyzaToLaba(rgbaToXyza(rgba)));
}

function labaToRgba(laba) {
	if(use_oklab == true) {
		return(oklabaToRgba(laba));
	} 
	return( xyzaToRgba(labaToXyza(laba)));
}

// convert srgba array directly to oklaba array.  Oklab color doesn't have that
// "muddy grey" bias toward magenta and purple that LAB color has. I think it
// looks better than Jake's original LAB implementation.  Check out
// https://en.wikipedia.org/wiki/Oklab_color_space for details. -jsj
export function rgbaToOklaba([r, g, B, A]) {

	// use a standard value for gamma.
	const gamma = 2.4;

	// normalize the colors to [0-1]
	let rLinear = r / 255;
	let gLinear = g / 255;
	let bLinear = B / 255;
	let ALinear = A / 255;

	// Convert standard sRGB to Linear RGB (apply inverse gamma)
	rLinear = rLinear > 0.04045 ? Math.pow((rLinear + 0.055) / 1.055, gamma) : rLinear / 12.92;
	gLinear = gLinear > 0.04045 ? Math.pow((gLinear + 0.055) / 1.055, gamma) : gLinear / 12.92;
	bLinear = bLinear > 0.04045 ? Math.pow((bLinear + 0.055) / 1.055, gamma) : bLinear / 12.92;

	// Transform Linear RGB to LMS "long medium short" space
	const l = 0.4122214708 * rLinear + 0.5363325363 * gLinear + 0.0514459929 * bLinear;
	const m = 0.2119034982 * rLinear + 0.6806995451 * gLinear + 0.1073969566 * bLinear;
	const s = 0.0883024619 * rLinear + 0.2817188376 * gLinear + 0.6299787005 * bLinear;

	// Apply non-linear response (cube root)
	const l_ = Math.cbrt(l);
	const m_ = Math.cbrt(m);
	const s_ = Math.cbrt(s);

	// Transform non-linear LMS to Oklab coordinates
	const L = 0.2104542553 * l_ + 0.7936177850 * m_ - 0.0040720468 * s_;
	const a = 1.9779984951 * l_ - 2.4285922050 * m_ + 0.4505937099 * s_;
	const b = 0.0259040371 * l_ + 0.7827717662 * m_ - 0.8086757660 * s_;

	return[L, a, b, ALinear];
}

// convert oklaba array back to srgba array.  Check out
// https://en.wikipedia.org/wiki/Oklab_color_space for details -jsj
export function oklabaToRgba([L, a, b, A]) {

	// use a standard value for gamma.
	const gamma = 2.4;

	// Transform Oklab to "long medium short" LMS space
	let l_ = L + 0.3963377774 * a + 0.2158037573 * b;
	let m_ = L - 0.1055613458 * a - 0.0638541728 * b;
	let s_ = L - 0.0894841775 * a - 1.2914855480 * b;

	// Cube the LMS components to get back to linear LMS space
	let l = l_ * l_ * l_;
	let m = m_ * m_ * m_;
	let s = s_ * s_ * s_;

	// Transform linear LMS space to linear RGB
	let rLinear = +4.0767416621 * l - 3.3077115913 * m + 0.2309699292 * s;
	let gLinear = -1.2684380046 * l + 2.6097574011 * m - 0.3413193965 * s;
	let bLinear = -0.0041960863 * l - 0.7034186147 * m + 1.7076147010 * s;

	// 4. Apply standard sRGB gamma correction (Linear RGB -> standard sRGB)
	const toSRGBComponent = (c) => {
		if (c <= 0.0031308) {
			return 12.92 * c;
		} else {
			return 1.055 * Math.pow(c, 1.0 / gamma) - 0.055;
		}
	};

	let r = toSRGBComponent(rLinear);
	let g = toSRGBComponent(gLinear);
	let B = toSRGBComponent(bLinear);

	// 5. Scale to [0, 255], clamp, and round to integers
	return [
	    Math.max(0, Math.min(255, Math.round(r * 255))),
	    Math.max(0, Math.min(255, Math.round(g * 255))),
	    Math.max(0, Math.min(255, Math.round(B * 255))),
	    Math.max(0, Math.min(255, Math.round(A * 255)))
	];
}

// Linear Interpoloation of LAB colors 'lerp_lab' Heheh nice function name,
// Jake, seriously.  The world needs more lerp.  I decided it was ok to lerp
// the alpha channel here too. -jsj
function lerp_lab(t, lab1, lab2)
{
	return ([
		lab1[0] + t * (lab2[0] - lab1[0]),
		lab1[1] + t * (lab2[1] - lab1[1]), 
		lab1[2] + t * (lab2[2] - lab1[2]), 
		lab1[3] + t * (lab2[3] - lab1[3])
	]);
}

// Given an array of the first 16 colors (in sRGBA format), and the foreground
// (normal) and background (normal) colors, and a parameter for "harmonious"
// behavior, returns a full 256 color pallet array in the sRGBA format.  NOTE
// that Jake's original code had the calling convention, (base16, bg, fg,
// harmonious) which I kept tripping over because it felt backwards.  
//
// Harmonious mode will substitute background/foreground for the black/white
// portions of the color cube (if provided), and will automatically ensure that
// the darker of fg/bg is used for the black corner.
function generate256Palette(base16, harmonious=true, fg, bg) {

	// Get eight corner colors maped into LAB color.
	const base8Lab = base16.slice(0,8).map((x)=>rgbaToLaba(x));

	if(harmonious == true) {
		// If supplied a fg/bg combo, use them instead of white/black.
		if((fg != undefined) && (bg != undefined)) {
			const fgLab = rgbaToLaba(fg);
			const bgLab = rgbaToLaba(bg);
			base8Lab[7] = fgLab;
			base8Lab[0] = bgLab;
		}

		// if harmonious is set to true, and theme is lightmode, then invert
		// the white/black corners.
		const is_light_theme = (base8Lab[0][0] >= base8Lab[7][0]);
		
		if(is_light_theme == true) {
			let swap = base8Lab[0];
			base8Lab[0] = base8Lab[7];
			base8Lab[7] = swap;
		} 

		// jsj use the lighter shade of White (which may have already been
		// swapped) or BrightWhite for the white corner.
		if (base8Lab[7][0] < rgbaToLaba(base16[15])[0]) {
			base8Lab[7] = rgbaToLaba(base16[15]);
		}

	}


	// start base256 off with the original base16 array.
	const base256 = [...base16];

	// Lerp the heck out of the first 240 colors.
	for(let r=0;r<6;r++) {
		const c0 = lerp_lab(r / 5, base8Lab[0], base8Lab[1]);
		const c1 = lerp_lab(r / 5, base8Lab[2], base8Lab[3]);
		const c2 = lerp_lab(r / 5, base8Lab[4], base8Lab[5]);
		const c3 = lerp_lab(r / 5, base8Lab[6], base8Lab[7]);

		for(let g=0;g<6;g++) {
			const c4 = lerp_lab(g / 5, c0, c1);
			const c5 = lerp_lab(g / 5, c2, c3);

			for(let b=0;b<6;b++) {
				const c6 = lerp_lab(b / 5, c4, c5);
				base256.push(labaToRgba(c6));
			}
		}
	}

	// And lerp the greyscale index range to match the fg/bg combo.
	
	if( use_jakes_greyscale == true ) {
		// Jake's orginal algorithm, lerp 24 shades from bg to fg.
		for(let i=0; i<24; i++) {
			const t= (i+1)/25;
			const lab = lerp_lab(t,base8Lab[0],base8Lab[7]);
			base256.push(labaToRgba(lab));
		
		}
	} else {
		// Jeff's algo for building the greyscale.  Note that the ansi 216
		// colorcube default already contains some grey values that are
		// distinct from the 24 grey ansi palette, at indexes
		// 16,59,102,145,188.  In the default combined 216+24 palette, that
		// means there are 30 shades of grey to choose from.  Instead of
		// lerping the 24 palette from bg to fg in one go, lerp it in segments
		// between the (possibly no longer grey) 216 palette grey points.
		// Subtle, but can make for more harmonius grey blends in extremely
		// color shifted palettes.
		let legs = [ [16,59,9],[59,102,4],[102,145,4],[145,188,4],[188,231,3] ];
		
		legs.forEach((l) => {
			let a = l[0];
			let b = l[1];
			let run = l[2];
			for(let i=0; i<run; i++) {
				const t= (i+1)/(run);
				const lab = lerp_lab(t,rgbaToLaba(base256[a]),rgbaToLaba(base256[b]));
				base256.push(labaToRgba(lab));
			}
		});
	}

	return(base256);
}

// given the current xterm theme, generate a new theme object that replaces the
// extendedAnsi parameter with a pallete generated by Jake's algorithm.
export function generateXterm256(theme,default_theme,harmonious=true) {

	// Select the xterm.js itheme color setting from either the current theme,
	// or from the default theme if not found in the current one.   Xterm.js
	// itheme api doesn't give a way to query the current setting of a color,
	// only the most recently set itheme object (which may not be complete.)
	const xterm16 = [
		theme?.black ?? default_theme.black,
		theme?.red ?? default_theme.red,
		theme?.green ?? default_theme.green,
		theme?.yellow ?? default_theme.yellow,
		theme?.blue ?? default_theme.blue,
		theme?.magenta ?? default_theme.magenta,
		theme?.cyan ?? default_theme.cyan,
		theme?.white ?? default_theme.white,
		theme?.brightBlack ?? default_theme.brightBlack,
		theme?.brightRed ?? default_theme.brightRed,
		theme?.brightGreen ?? default_theme.brightGreen,
		theme?.brightYellow ?? default_theme.brightYellow,
		theme?.brightBlue ?? default_theme.brightBlue,
		theme?.brightMagenta ?? default_theme.brightMagenta,
		theme?.brightCyan ?? default_theme.brightCyan,
		theme?.brightWhite ?? default_theme.brightWhite
	];

	// This takes the css colors from the theme and builds and sRGBA array of
	// them.
	const base16 = xterm16.map((x)=>cssColorToRGBAarray(x));
	const fg = cssColorToRGBAarray(theme?.foreground ?? default_theme.foreground);
	const bg = cssColorToRGBAarray(theme?.background ?? default_theme.background);

	const base256 = generate256Palette(base16,harmonious,fg,bg);

	const newtheme = {...theme};
	newtheme.extendedAnsi = base256.slice(16).map((x)=>rgbaArrayToHexcolor(x));
	return(newtheme);

}

