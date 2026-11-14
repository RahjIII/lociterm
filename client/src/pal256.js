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

function rgbaArrayToHexcolor(rgba) {
	
	let color = "#";
	color += rgba[0].toString(16).toUpperCase().padStart(2, '0');
	color += rgba[1].toString(16).toUpperCase().padStart(2, '0');
	color += rgba[2].toString(16).toUpperCase().padStart(2, '0');
	color += rgba[3].toString(16).toUpperCase().padStart(2, '0');
	return(color);

}


function srgbChToLin(channel) {
	const c = channel/255.0;  // convert to float
	return ((c <= 0.04045)? (c / 12.92) : (Math.pow((c + 0.055) / 1.055, 2.4)));
}

function linToSrgbCh(channel) {
	const c = (channel <= 0.0031308)? (12.92 * channel) : (1.055 * Math.pow(channel, 1 / 2.4) - 0.055);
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

function rgbaToLaba(rgba) {
	return( xyzaToLaba(rgbaToXyza(rgba)));
}

function labaToRgba(laba) {
	return( xyzaToRgba(labaToXyza(laba)));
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
				//base256.push([128,128,128,128]);
			}
		}
	}

	// And lerp the greyscale index range to match the fg/bg combo.
	for(let i=0; i<24; i++) {
		const t= (i+1)/25;
		const lab = lerp_lab(t,base8Lab[0],base8Lab[7]);
		base256.push(labaToRgba(lab));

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
