// lociprefs.js - LociTerm user preferences
// Created: Mon Mar  3 11:49:41 AM EST 2025
// $Id: $

// Copyright © 2025 Jeff Jahr <malakai@jeffrika.com>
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
//


// LociPrefs contains the full set of default values for any and all of the
// preferences that can be set, and is always loaded first.  User's saved prefs
// are loaded on top of the default set.
import LociPrefs from './default_prefs.json';
import ProtectedPrefs from './protected_prefs.json';
import ProhibitedPrefs from './prohibited_prefs.json';

// Themes contain pref deltas from the default set.  Themes do not have to
// define every value, and should NOT define values for things that a user
// probably doesn't want re-themeed- like the location of the menus or grids.
import lociThemes from './themes.json';

// Javascript does kind of suck.
import * as ObjDeep from './objdeep.js';
import * as Pallete256 from './pal256.js';

class LociPreferences {

	constructor(lociterm,storageKey="lociprefs") {

		// Link to containing lociterm.
		this.lociterm = lociterm;
		// The localStorage key under which this instance saves its data.
		this.storageKey = storageKey;
		this.defaultPrefs = LociPrefs;
		this.protectedPrefs = ProtectedPrefs;
		this.prohibitedPrefs = ProhibitedPrefs;
		this.merged = {};
		this.mergedLauncher = {};
		this.askabout = {};
		this.askdenied = false;
		this.googleImports = new Array;
		this.menuhandler = this.lociterm.menuhandler;
		this.protect = false;
		this.autosave = false;
		
	}

	Init() {
		this.menuhandler.mydiv.appendChild(this.create_askprefs());
		this.reset("init");
	}

	get(path) {
		return(this.findobj(path,this.merged));
	}

	set(path,val) {
		let delta={};
		this.setobj(path,delta,val);
		this.apply(delta);
	}

	findobj(path,obj) {
		return path.split('.').reduce(
			(p, c) => { return p ? p[c] : null },
			obj
		)
	}

	setobj(path,obj,val) {
		let keys = path.split(".");
		let lastkey = keys.pop();
		let spot = keys.reduce(
			(o,p)=> {
				if( o[p] === undefined ) {
					o[p] = {};
				}
				return(o[p]);
			},
			obj
		);
		spot[lastkey] = val;
		return(val);
	}

	// Re-apply the default prefs.  The default prefs file contains defaults
	// for every possible option.  Its not always good, like say on a theme
	// update, to reset certain terminal or accessibility operating parameters,
	// so reset() has an option "soft" that defaults to not doing that.
	// reset("init") will re-apply the entire file, user prefs be damned.
	reset(how="soft") {

		if(how == "init") {
			// Reset to factory defaults.
			this.apply(this.defaultPrefs);
			// Load the first theme
			this.apply(lociThemes[0]);
			this.lociterm.menuhandler.applyMenuNo(0);
			this.load(this.storageKey);
			this.autosave = true; // After init and load, changes always save.
			this.protect = true;  // After init and load, protect the prefs.
		} else if(how == "hard") {
			this.merged = {};
			this.save();
			this.reset('init');
		} else {  // "soft"
			// filter out certain user-facing prefs so they aren't asked about
			// again.
			let blob = ObjDeep.strip(this.defaultPrefs,this.protectedPrefs);
			this.apply(blob);
		}
	}

	// Do what you've got to do to apply the pref delta.  If its in the delta,
	// its going into the system.  To ask the user about protected elements,
	// use applyWithPermission(). 
	apply(delta) {

		let reflow = false;  // set to true if applyXtermoptions needs to be forced.
		let updateTextMatchesTerminal = false;
		const setProperty = ((x,y) => document.documentElement.style.setProperty(x,y));

		// Apply LociTerm elements.
		if(delta.lociterm) {
			if(delta.lociterm.encoding) {
				this.lociterm.encoding = delta.lociterm.encoding;
			}
		}

		// if fontPrefix exists, it creates or replaces fontFamily.  This makes
		// it a lot easier for themes to use the same fallback fonts that
		// lociterm default_preferences.json calls for.  Themes that want full
		// control of the font set should use fontFamily.  Themes that only
		// want to add onto the font list should use fontPrefix.
		const addFontFamily = (x) => {
			if(x==undefined) return;
			if(x.fontPrefix != undefined) {
				x.fontFamily = x.fontPrefix;
				x.fontFamily += ", ";
				x.fontFamily += 
					(x.fontFallback || this.defaultPrefs.ui.fontFallback);
				delete x.fontPrefix;
				console.log(`Built fontFamily: '${x.fontFamily}'`);
			}
		}
		addFontFamily(delta.ui);
		addFontFamily(delta.xtermoptions);

		// Apply Font elements.  Gotta do this wrangling because the delta
		// theme may have been loaded via GMCP well after the application has
		// started, and the font face won't have been added to the dom yet.
		if(delta.fonts) {
			delta.fonts.forEach((spec) => {
				// look for the "googleImport" key, and add perhaps add that
				// import into the stylesheet.
				if(spec.googleImport) {
					let importurl = undefined;
					try {
						// verify that the hostname matches google's.
						importurl = new URL(spec.googleImport);
						if( (importurl.hostname != "fonts.googleapis.com") && 
							(importurl.hostname != "fonts.bunny.net")
						) {
							console.log(`The googleImport type is not supported for ${importurl.hostname}.`);
							importurl = undefined;
						}
					} catch (error) {
						console.log(`The googleImport url isn't valid. ${error}`);
					}
					if(importurl) {
						if(this.googleImports[importurl.href] == undefined) {
							console.log(`adding rule to import ${importurl.href}`);
							const style = document.createElement('style');
							document.head.appendChild(style);
							style.sheet.insertRule(`@import url("${importurl.href}");`,0);
							// Set the spec.fontFamily to the familes in the
							// query so that they will all get loaded below.
							spec.fontFamily = importurl.searchParams.getAll("family").join(", ");
							this.googleImports[importurl.href] = 1;
						} else {
							console.log(`already imported ${importurl.href}`);
						}
					}
				}

				// See if the fontFamily is already registered.
				if(spec.fontFamily) {
					document.fonts.ready.then(()=> {
						const fontArray = [...document.fonts];
						for (let face of spec.fontFamily.split(", ")) {
							face = face.split(':')[0].toLowerCase();
							let font = fontArray.find((x) => x.family.toLowerCase() == face);
							if(font == undefined) {
								// firefox is putting some font names into
								// fontArray wrapped in quotes.
								font = fontArray.find(
									(x) => x.family.toLowerCase() == `"${face}"`
								);
							}

							if(font == undefined) {
								// the font isn't registered yet.
								if(spec.srcUrl) {
									// load and register it from the one provided url.
									let font = new FontFace( spec.fontFamily, `url("${spec.srcUrl}"`, {});
									document.fonts.add(font);
									// Careful, this is a promise and doesn't execute immediately!
									font.load().then((loaded) => {
										console.log(`Theme Font loaded for '${loaded.family}'`);
										this.applyFonts(delta.xtermoptions?.fontFamily);
									}).catch((err) => {
										console.error(`Theme Font load for '${font.family}' failed:`, err);
									});
								} else {
									console.log(`Theme Font '${face}' is NOT in document yet and no spec.url to load.`);
									// the new css rule needs a chance to run,
									// and I can't find a loading callback for
									// it, so this next line delays an
									// applyFonts until after another pass
									// through the main event loop.  It could
									// probably use a 'retry countdown' to keep
									// it from constantly retrying on a truely
									// bad $face.  But for now, oh well.
									setTimeout( ()=>{console.log('retry'); this.apply(delta)}, 1000);
								}
							} else {
								if(font.status == "unloaded") {
									console.log(`Theme Font ${font.family} status was ${font.status}, will load.`);
									font.load().then((loaded) => {
										console.log(`Theme Font loaded for '${loaded.family}'`);
										this.applyFonts(delta.xtermoptions?.fontFamily);
									}).catch((err) => {
										console.error(`Theme Font load for '${font.family}' failed:`, err);
									});
								}
							}
						}
					});
				}
			});
		}

		// Apply UI elements.
		if(delta.ui) {

			// if anything in the ui has changed, best update the
			// TextMatchesTerminal settings.
			updateTextMatchesTerminal = true;	

			// ui.themename is the trigger for loading up one of the saved
			// themes.
			if(delta.ui.themename) {
				let themeno = this.lociterm.lociThemes.findIndex(
					(x)=>x.name == delta.ui.themename
				);
				let blob = {};
				if(themeno > -1) {
					blob = structuredClone(this.lociterm.lociThemes[themeno]);
				} else {
					blob = structuredClone(this.defaultPrefs);
				}
				if(blob.name !== undefined) {
					delete blob.name;
				}
				if(blob.ui && blob.ui.themename) {
					delete blob.ui.themename;
				}

				// Apply it, with permission.
				this.applyWithPermission(blob);

			}

			if(delta.ui.fingerSize != undefined) {
				document.documentElement.style.setProperty('--finger-size', delta.ui.fingerSize);
			}
			if(delta.ui.fontSize != undefined) {
				document.documentElement.style.setProperty('--font-size', delta.ui.fontSize);
			}

			// simple mapping from pref.json to internal css variables.
			let uiparams = [
				[delta.ui.primaryColor, '--ui-primary-color'],
				[delta.ui.primaryAltcolor, '--ui-primary-altcolor'],
				[delta.ui.secondaryColor, '--ui-secondary-color'],
				[delta.ui.textColor, '--ui-text-color'],
				[delta.ui.accentColor, '--ui-accent-color'],
				[delta.ui.accentAltcolor, '--ui-accent-altcolor'],
				[delta.ui.linkColor, '--ui-link-color'],
				[delta.ui.visitedColor, '--ui-visited-color'],
				[delta.ui.borderColor, '--ui-border-color'],
				[delta.ui.borderRadius, '--ui-border-radius'],
				[delta.ui.borderStyle, '--ui-border-style'],
				[delta.ui.borderWidth, '--ui-border-width'],
				[delta.ui.boxShadow, '--ui-box-shadow'],
				[delta.ui.background, '--background-color'],
				[delta.ui.fontFamily, '--ui-font-family']
			];
			uiparams.forEach( pair => {
				if(pair[0] != undefined) {
					document.documentElement.style.setProperty(pair[1],pair[0]);
				}
			});
			

			if(delta.ui.termScrollBar != undefined) {
				if(delta.ui.termScrollBar == true) {
					document.documentElement.style.setProperty('--terminal-sb-visibility', "block");
					document.documentElement.style.setProperty('--terminal-sb-display', "block");
					document.documentElement.style.setProperty('--terminal-sb-width', "auto");
				} else {
					document.documentElement.style.setProperty('--terminal-sb-visibility', "hidden");
					document.documentElement.style.setProperty('--terminal-sb-display', "hidden");
					document.documentElement.style.setProperty('--terminal-sb-width', "none");
				}
				reflow = true;
			}

			if(delta.ui.terminalMargin != undefined) {
				document.documentElement.style.setProperty('--terminal-margin', delta.ui.terminalMargin );
				reflow = true;
			}

			if(delta.ui?.term256mode != undefined) {
				delta = ObjDeep.merge(delta, 
					{ "xtermoptions": { "theme": { } } }
				);
			}

			if(delta.ui?.showTypingAnnouncements != undefined) {
				//console.log(`ui.showTypingAnnouncements to ${delta.ui?.showTypingAnnouncements}`);
			}

		}

		// Apply the sfx preferences.
		if(delta.sfx) {
			if(delta.sfx.mcmpPlayAudio != undefined) {
				this.lociterm.gmcp.mod("ClientMedia").enabled = delta.sfx.mcmpPlayAudio;
				if(delta.sfx.mcmpPlayAudio == false) {
					this.lociterm.gmcp.mod("ClientMedia").stop({});
				}
			}
			if(delta.sfx.mcmpShowCaptions != undefined) {
				this.lociterm.gmcp.mod("ClientMedia").cc = delta.sfx.mcmpShowCaptions;
			}
		}

		// apply prefrences for the menu tree
		if(delta.menu !== undefined) {
			
			if(delta.menu.fade != undefined) {
				document.documentElement.style.setProperty('--menufade-hidden', delta.menu.fade);
			}

			if(delta.menu.shrink != undefined) {
				if(delta.menu.shrink == true) {
					setProperty('--menushrink-rows','var(--menubox-rows-closed)');
					setProperty('--menushrink-columns','var(--menubox-columns-closed)');
				} else {
					setProperty('--menushrink-rows','var(--menubox-rows-open)');
					setProperty('--menushrink-columns','var(--menubox-columns-open)');
				}
			}

			if(delta.menu.bgridAnchor != undefined) {
				let anchor = delta.menu.bgridAnchor;
				if( anchor[0] == 't' ) {
					document.documentElement.style.setProperty('--bgridAnchor-top', "0");
					document.documentElement.style.setProperty('--bgridAnchor-bottom', 'unset');
				} else {
					document.documentElement.style.setProperty('--bgridAnchor-top', 'unset');
					document.documentElement.style.setProperty('--bgridAnchor-bottom', "var(--finger-size)");
				}
				if( anchor[1] == 'l' ) {
					document.documentElement.style.setProperty('--bgridAnchor-left', "0");
					document.documentElement.style.setProperty('--bgridAnchor-right', 'uset');
				} else {
					document.documentElement.style.setProperty('--bgridAnchor-left', 'unset');
					document.documentElement.style.setProperty('--bgridAnchor-right', "0");
				}
			}

			if(delta.menu?.menuboxBackground != undefined) {
				document.documentElement.style.setProperty('--menubox-background', delta.menu.menuboxBackground);
			}

			if(delta.menu?.menuboxForeground != undefined) {
				document.documentElement.style.setProperty('--menubox-foreground', delta.menu.menuboxForeground);
			}

			if(delta.menu.menusideAnchor != undefined) {
				let anchor = delta.menu.menusideAnchor;
				if( anchor[0] == 't' ) {
					document.documentElement.style.setProperty('--menuside-open-top', 0);
					document.documentElement.style.setProperty('--menuside-open-bottom', 'unset');
					document.documentElement.style.setProperty('--menuside-close-top', "-100%");
					document.documentElement.style.setProperty('--menuside-close-bottom', 'unset');
				} else {
					document.documentElement.style.setProperty('--menuside-open-top', 'unset');
					document.documentElement.style.setProperty('--menuside-open-bottom', 'var(--nerfbar-offsetHeight)');
					document.documentElement.style.setProperty('--menuside-close-top', 'unset');
					document.documentElement.style.setProperty('--menuside-close-bottom', "-100%");
				}
				if( anchor[1] == 'l' ) {
					document.documentElement.style.setProperty('--menuside-open-left', 0);
					document.documentElement.style.setProperty('--menuside-open-right', 'unset');
					document.documentElement.style.setProperty('--menuside-close-left', "-100%");
					document.documentElement.style.setProperty('--menuside-close-right', 'unset');
				} else {
					document.documentElement.style.setProperty('--menuside-open-left', 'unset');
					document.documentElement.style.setProperty('--menuside-open-right', 0);
					document.documentElement.style.setProperty('--menuside-close-left', 'unset');
					document.documentElement.style.setProperty('--menuside-close-right', "-100%");
				}
			}

			if(delta.menu.inline != undefined) {
				if( (typeof delta.menu.inline == "object") &&
					(Object.keys(delta.menu.inline).length > 0 )
				) {
					this.lociterm.mydiv.insertBefore(
						this.lociterm.menuhandler.create_custom_menus(delta.menu.inline),
						this.lociterm.mydiv.firstChild
					);
				} else {
					// No, don't reset to default, just do nothing.
					// this.lociterm.menuhandler.applyMenuNo(0);
				}
			}

			if(delta.menu.themename != undefined) {
				this.lociterm.menuhandler.applyMenuName(delta.menu.themename);
			}

			if(delta.menu.launcher != undefined) {
				this.applyLauncher(delta);
			}


		}

		if(delta.name != undefined) {
			this.lociterm.themeName = delta.name;
			updateTextMatchesTerminal = true;	
		}
	
		// CRT options
		if(delta.crtoptions != undefined) {
			this.lociterm.crtfilter.update(delta.crtoptions);
		}

		// Apply the xtermjs specific theme items.
		if( delta.xtermoptions != undefined) {
			updateTextMatchesTerminal = true;	
			this.applyXtermoptions(delta);
			if(delta.xtermoptions.fontFamily != undefined) {
				this.applyFonts(delta.xtermoptions.fontFamily);
			}
			reflow == false;
		}

		if(reflow === true) {
			this.applyXtermoptions(delta);
		}

		if((updateTextMatchesTerminal == true) || 
			(delta.nerf?.textMatchesTerminal != undefined)
		) {
			const setProperty = ((x,y) => document.documentElement.style.setProperty(x,y));
			if( (delta.nerf?.textMatchesTerminal || 
				this.merged.nerf?.textMatchesTerminal || false) == false
			) {
				// These properties are found inside the ui theme
				setProperty('--nerfbar-text-foreground', 
					delta.ui?.textColor || 
					this.merged.ui?.textColor
				);
				setProperty('--nerfbar-text-background',
					delta.ui?.primaryColor || 
					this.merged.ui?.primaryColor
				);
				setProperty('--nerfbar-text-fontfamily',
					delta.ui?.fontFamily || 
					this.merged.ui?.fontFamily
				);
				setProperty('--nerfbar-text-fontsize',
					delta.ui?.fontSize || 
					this.merged.ui?.fontSize
				);
			} else {
				// These properties are found inside the terminal and
				// terminal theme.
				setProperty('--nerfbar-text-foreground', 
					delta.xtermoptions?.theme?.foreground || 
					this.merged.xtermoptions?.theme?.foreground
				);
				setProperty('--nerfbar-text-background',
					delta.xtermoptions?.theme?.background || 
					this.merged.xtermoptions?.theme?.background
				);
				setProperty('--nerfbar-text-fontfamily',
					delta.xtermoptions?.fontFamily || 
					this.merged.xtermoptions?.fontFamily
				);
				let fontSize = ((delta.xtermoptions?.fontSize) || 
					(this.merged.xtermoptions?.fontSize)
				);
				// the xterm fontSize doesn't have units, and is assumed to
				// be px.  The nerf textarea is an html element, and needs
				// the units.
				fontSize += 'px';

				setProperty('--nerfbar-text-fontsize', fontSize);
			}
		}

		if(delta.nerf) {

			if(delta.nerf.enabled != undefined) {
				if(this.lociterm.echo_mode == 3) {
					if(delta.nerf.enabled == true) {
						this.lociterm.nerfbar.open();
					} else {
						this.lociterm.nerfbar.close();
					}
				} else {
					/* open the nerfbar. */
					this.lociterm.nerfbar.open();
					this.lociterm.nerfbar.nofade();
				}
			}

			if(delta.nerf.hideExtraControls != undefined) {
				if(delta.nerf.hideExtraControls == true) {
					document.documentElement.style.setProperty('--nerfbar-extras-display', 'none' );
					document.documentElement.style.setProperty('--nerfbar-extras-padding', '0px' );
				} else {
					document.documentElement.style.setProperty('--nerfbar-extras-display', 'flex' );
					document.documentElement.style.setProperty('--nerfbar-extras-padding', '0.25em' );
				}
				if( this.lociterm.nerfbar?.nerfstate === "active" ) {
					// flash the nerfbar so that it resizes the ui.
					this.lociterm.nerfbar.close();
					this.lociterm.nerfbar.open();
				}
			}
		}

		if(delta.vitals) {
			if(delta.vitals.enabled != undefined) {
				if(delta.vitals.enabled == true) {
					this.lociterm.vitalsbar.open();
				} else {
					this.lociterm.vitalsbar.close();
				}
				this.lociterm.vitalsbar.enabled = delta.vitals.enabled;
			}
			if(delta.vitals.showUncommon != undefined) {
				this.lociterm.vitalsbar.showUncommon = delta.vitals.showUncommon;
				this.lociterm.vitalsbar.update();
			}
			if(delta.vitals.showRangeless != undefined) {
				this.lociterm.vitalsbar.showRangeless = delta.vitals.showRangeless;
				this.lociterm.vitalsbar.update();
			}
			// simple mapping from pref.json to internal css variables.
			let uiparams = [
				[delta.vitals.baseColor, '--vitalsbar-base-color'],
				[delta.vitals.emptyColor, '--vitalsbar-empty-color'],
				[delta.vitals.optimumColor, '--vitalsbar-optimum-color'],
				[delta.vitals.subOptimumColor, '--vitalsbar-suboptimum-color'],
				[delta.vitals.evenLessGoodColor, '--vitalsbar-even-less-good-color']
			];
			uiparams.forEach( pair => {
				if(pair[0] != undefined) {
					document.documentElement.style.setProperty(pair[1],pair[0]);
				}
			});

		}

		// apply any package directive.
		this.applyPackager(delta);

		// merge this apply delta to the general prefs 
		// this.merged = { ...this.merged, ...delta };  NOPE
		// Object.assign(this.merged,delta);  NOPE
		// Damn you, javascript!
		this.merged = ObjDeep.merge(this.merged,delta);

		if(this.autosave) {
			this.save();
		}
	}

	// Apply the pref delta, asking for permission if required.
	applyWithPermission(delta) {

		// first, strip out the prohibited ones.
		delta = this.getProtectedPrefs(
			delta,
			this.prohibitedPrefs
		).allow;

		// Sort the blob into allowed and gated preferences.
		const prefset = this.getProtectedPrefs(
			ObjDeep.delta(delta,this.merged),
			this.protectedPrefs
		);
		// apply the permitted prefs immediately.
		this.apply(prefset.allow);

		// ask the user about the others.
		if(Object.keys(prefset.ask).length !=0) {
			this.askProtectedPrefs(prefset.ask);
		}

	}

	save(key=undefined) {
		if(key===undefined) {
			key = this.storageKey;
		}
		let value = JSON.stringify(ObjDeep.delta(this.merged,this.defaultPrefs));
		localStorage.setItem(key,value);
	}

	load(key=undefined) {
		if(key===undefined) {
			key = this.storageKey;
		}
		let value = localStorage.getItem(key);
		if(value != null) {
			this.apply(JSON.parse(value));
		}
	}

	// apply the xtermoption part of our show.  Can be called from a
	// promise.then for ensuring that the fonts are loaded.
	applyXtermoptions(delta={}) {
		if(delta.xtermoptions) {
			this.lociterm.terminal.options = { ...delta.xtermoptions };
			if(delta.xtermoptions.theme != undefined) {
				if( 1 ) {  // Just be harmonious.
					// modulate the 256col pallete to match.  The default theme
					// has to be passed in, because xterm.js (annoyingly)
					// doen't have a way to return the current theme values-
					// only the values that were most recently set.
					let theme256 = Pallete256.generateXterm256(
						delta.xtermoptions.theme,
						LociPrefs.xtermoptions.theme
					);
					// since theme256 is a new object, it doesn't need a spread
					// to be recognized by xterm.js itheme api.
					this.lociterm.terminal.options.theme = theme256;
				} else { 
					// Apply the delta without modification of the extentedAnsi
					// parameter.  That it is being done with a spread operator
					// is part of the xterm.js api.  The 'theme' variable has
					// to be set to a new object for xterm.js to notice that it
					// has changed.
					this.lociterm.terminal.options.theme = { ...delta.xtermoptions.theme };
				}
			}
		}
		this.lociterm.fitAddon.fit();
		this.lociterm.terminal.scrollToBottom();
		this.lociterm.terminal.refresh(0,this.lociterm.terminal.rows-1);
		this.lociterm.onWindowResize(); 
		return;
	}

	applyFonts(fontList=undefined) {
		// telling xtermjs to load back to an initial font seems to let the
		// next request go through after xtermjs has failed to render the font
		// correctly.
		let flash = {"xtermoptions": {"fontFamily": ""}};
		let delta = {"xtermoptions": {}};
		delta.xtermoptions.fontFamily = fontList;
		
		document.fonts.ready.then((fontFaceSet)=> {
			//console.log(`applyFonts: fonts in "${fontList}" are ready.`);
			this.applyXtermoptions(flash);
			this.applyXtermoptions(delta);
		});
	}

	// apply and package manager changes.
	applyPackager(delta={}) {
		if(delta.packager?.urltext !== undefined) {
			// urltext defaults to false to indicate unsetness.
			if(typeof delta.packager.urltext === 'string') {
				this.fetchExternalPkg(delta.packager.urltext);
			}
		}
	}

	// apply changes to the currently installed menu button[0]
	applyLauncher(delta={}) {
		if(delta.menu?.launcher === undefined) return;
		const merged = ObjDeep.merge(this.mergedLauncher,delta.menu.launcher);
		const newbutton = this.lociterm.menuhandler.create_menubox_launcher(merged);
		const menubox = document.getElementById("menubox");
		menubox.firstElementChild.remove();
		menubox.prepend(newbutton);
		this.mergedLauncher = merged;
	}

	askProtectedPrefs(delta={}) {
		if(this.protect == false) {
			this.askabout = {};
			return;
		}
		if(this.askdenied == true) {
			if(JSON.stringify(delta) == JSON.stringify(this.askabout)) {
				// the last ask was denied, and the request is exactly the
				// same, so don't bother asking again.
				return;
			}
		}
		this.askabout = delta;
		this.askdenied = false;
		setTimeout(()=>{this.menuhandler.open(`${this.menuname}`)},100);
	}

	create_askprefs(menuname="sys_askprefs") {
		
		this.menuname = menuname;

		let handle = this.lociterm.menuhandler.create_generic_live_window(
			menuname,
			"Preference Update",
			()=>this.create_askprefs(menuname), // required fn pointer back to this function.
		);

		if(handle.wait) {
			return(handle.overlay);
		}

		let win = handle.content;
		win.classList.add("askprefs");

		// clear out whatever was there.
		while(win.children[0] != undefined) {
			win.children[0].remove();
		}
		let l = document.createElement('p');
		l.innerText = "A theme has asked to change your preferences:";
		win.appendChild(l);
		let ul = document.createElement('ul');
		win.appendChild(ul);

		let verbose = ObjDeep.intersect(this.protectedPrefs,this.askabout);

		const addItem = (k,v,p)=> {
			if(typeof v === 'object') return;
			l = document.createElement('li');
			l.innerText = v;
			ul.appendChild(l);
		};

		ObjDeep.forEachDeep(verbose,addItem);

		l = this.menuhandler.create_generic_button(
			`${this.menuname}_allow`,
			'Allow', 
			'submit',
			((e)=>{ 
				this.apply(this.askabout);
				this.askabout = {};
				this.askdenied = false;
				this.menuhandler.done();
			})
		);
		win.appendChild(l);

		l = this.menuhandler.create_generic_button(
			`${this.menuname}_Deny`,
			'Deny', 
			'submit',
			((e)=>{ 
				// really, a "deny" should save the answer and never bother the
				// user about this again in this session. (It might get
				// annoying on game reconnects if a GMCP protocol keeps trying
				// to apply the theme).  Maybe call that out in the TODO file.
				this.askdenied = true;
				this.menuhandler.done();
			})
		);
		win.appendChild(l);

	}

	// takes prefs and a set of protected elements, sorts prefs into ones that
	// are allowed, and ones that require asking first by the protection gates.
	getProtectedPrefs(prefs,gates) {
		
		const ret = { allow: {}, ask: {} };
		const gatemap = ObjDeep.newMapFromLeaves(gates);

		ret.allow = structuredClone(prefs);

		gatemap.forEach((value,key,map)=> {
			const orig = ObjDeep.findobj(key,prefs);
			if(orig !== undefined && orig !== null) {
				ObjDeep.setobj(key,ret.ask,orig);
			}
			ObjDeep.delobj(key,ret.allow);
		});

		return(ret);

	}

	// Parses an external package urltext, then fetches and applies it.
	async fetchExternalPkg(urltext) {

		if(urltext == undefined) {
			return(Promise.resolve());
		}

		let u = undefined;

		// force a little sanity onto the the thing.
		try { u = new URL(urltext); } catch (err) {
			let msg = `📦 ${err.message}`;
			this.menuhandler.update_oob_message(msg);
			return(Promise.resolve(msg));
		}

		this.menuhandler.update_oob_message(`📦 Fetching package '${u.href}'`);
		await fetch(u.href, {mode: 'cors'})
		.then( response=>{ 
				if(response.ok) {
					return(response.text());
				} else {
					this.menuhandler.update_oob_message(`📦 HTTP error: ${response.status} ${response.statusText}`);
					return(undefined);
				}
			},
			failure=>{
				let msg = `📦 Package ${failure.message}.  This may be due to an unsupported URL, or a CORS configuration issue on the remote server.`;
				return(Promise.reject(msg));
			}
		)
		.then( pkgdata=>{
				if(pkgdata == undefined) {
					return(Promise.reject(""));
				}
				let blob;
				try {
					blob = JSON.parse(pkgdata);
				} catch {
					let msg = `📦 Invalid package format.`;
					return(Promise.reject(msg));
				}

				// Try an integrate it into the theme systems.
				let themeno = this.lociterm.lociThemes.findIndex(
					(x)=>{ return(x.name == (blob.name || blob.ui?.themename)) }
				);
				if(themeno == -1) {
					this.lociterm.lociThemes.push(blob);
				}

				// Try an integrate it into the menu systems.
				if(blob.menu?.inline != undefined) {
					let menuno = this.lociterm.menuhandler.menuThemes.findIndex(
						(x)=>{ return(x.name == (blob.menu?.inline?.name || blob.name || blob.ui?.themename)) }
					);
					if(menuno == -1) {
						this.lociterm.menuhandler.menuThemes.push(blob.menu.inline)
					}
				}

				// make it so.  Do a soft reset to the default_prefs and apply
				// the blob against the running prefs.
				this.reset();
				this.applyWithPermission(blob);

				this.menuhandler.update_oob_message(`📦 Package Loaded.`);
				return(Promise.resolve(undefined));
			}
		)
		.catch( error=> {
			this.menuhandler.update_oob_message(error);
		});
	}
}

export { LociPreferences }

