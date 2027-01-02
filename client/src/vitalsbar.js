// vitalsbar.js - pitiful gmcp char.vitals display
// Created: Sun Dec 27 01:06:49 PM EST 2026

// Copyright © 2026-2027 Jeff Jahr <malakai@jeffrika.com>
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
// I relented, and added a char.vitals compatible "gui hitpoint bar" display.
// Some games just are never going to have a decent text-only interface, and
// are really hard to play without these bars it turns out.  I personally
// dislike this kind of hybrid UI thing.  Any text game MUD worth MY playing
// time ought to be able to show this data in the terminal text way better than
// this crummy gmcp ad-hoc protocol allows.  However, after having scanned a
// lot of games, it is a very highly supported mud extension.  -jsj

class VitalsBar {

	constructor(lociterm,elementid) {

		this.lociterm = lociterm;
		if ((this.mydiv = document.getElementById(elementid)) == undefined) {
			this.mydiv = document.createElement('div');
			this.mydiv.id=`${elementid}`;
			this.lociterm.mydiv.appendChild(this.mydiv);
		}
		this.mydiv.classList.add('vitalsbar');
		this.mydiv.setAttribute("aria-label","Vital Stats Bar");

		document.documentElement.style.setProperty(
			'--vitalsbar-offsetHeight', 
			`${this.mydiv.offsetHeight}px`
		);
		
		// list of common vitals variables, in a preferred display order, with
		// a human readable label.  There's a char.statusvars message or
		// something like that for sending lables around, but I couldn't find a
		// game that uses is.  I'll add that sometime if it seems needed.
		this.common = [
			["hp","Hp"],
			["mana","Mana"],
			["mp","Mana"],
			["sp","Spell"],
			["move","Move"],
			["moves","Move"],
			["mv","Move"],
			["fp","Fatigue"],
			["wp","Wp"],
			["op","Enemy"],
			["ep","Enemy"]
		];

		// Ok to show data values that arent in this.common?
		this.showUncommon = true;
		// Ok to show data values that do not represent a range?  (text only ones)?
		this.showRangeless = true;
		// show the window, or not, set by user preference.
		this.enabled = true;

		this.meters = {};
		this.lastheight = 0;
		this.create_vitalsbar();
	}

	// phase 2 init procedure. 
	Init() {
		this.mh = this.lociterm.menuhandler;
		this.mh.mydiv.appendChild(this.lociterm.vitalsbar.create_prefs());

		this.enabled = this.lociterm.pref.get('vitals.enabled');
		this.showUncommon = this.lociterm.pref.get('vitals.showUncommon');
		this.showRangeless = this.lociterm.pref.get('vitals.showRangeless');

		// vitalsbar is going to write out its most recent update so that when
		// a mobile browser switches view then comes back to lociterm, it can
		// put the bar back in place without waiting for a new update from the
		// game.
		const events = [ "visibilitychange","pageshow","pagehide", "resume", "freeze"];
		events.forEach( (i)=> {
			window.addEventListener(i,
				(e)=>{ 
					if(document.visibilityState == 'hidden') {
						this.serializeSave(); 
					}
				},
				{ capture: false }
			);
		});
	}

	// Add the VitalsBar definition to the DOM.
	create_vitalsbar() {
		let box = this.mydiv;

		return(box);
	}

	// return a sort order on a vital stat.  Common entities sort above
	// unknowns.  Two commons sort in common order, two unkowns in
	// alphabetical.
	vitalsCompare(a,b) {
		let aidx = this.common.findIndex( x => x[0]==a );
		let bidx = this.common.findIndex( x => x[0]==b );

		// neither are a known field? Compare alphabetically.
		if( (aidx < 0) && (bidx < 0) ) {
			return a.localeCompare(b);
		}

		// one is known, the other isn't
		if(bidx < 0) return(-1);
		if(aidx < 0) return(1);

		// sort order from the array.
		if(aidx > bidx) return(1);
		if(aidx < bidx) return(-1);

		// equal.
		return(0);
	}

	// remove and replace the data in the vitalsbar.  first did incremental
	// updates on all the widgets because I thought I was going to be able to
	// transition-animate the meters, but support for that isn't working well
	// across browsers, and it complicates the code. So to heck with it.
	// Remove and re-draw every time.
	update(vitals=undefined) {

		if(this.enabled != true) return;

		vitals = vitals || [];

		vitals = vitals.sort((a,b)=>this.vitalsCompare(a.name,b.name));
		
		this.vitals = vitals;
		//this.serializeSave(this.mydiv.id);

		let lastheight = this.mydiv.getBoundingClientRect(this.mydiv).height;

		// ditch all of the existing widgets.
		this.meters = {};
		while(this.mydiv.children[0] != undefined) {
			this.mydiv.children[0].remove();
		}

		// loop over all of the stats
		for(const item of vitals) {
			
			let commonidx = this.common.findIndex( x => x[0]== item.name );
			if( (this.showUncommon == false) && (commonidx < 0) ) {
				continue;
			}

			// add the ui elements to the dom
			let g = structuredClone(item);
			this.meters[item.name] = g;
			let len = Object.keys(this.meters).length;
			g.id = `${this.mydiv.id}_${len}`

			let displayname;
			if(commonidx >= 0) {
				displayname = this.common[commonidx][1];
			} else {
				displayname = item.name;
			}
			
			if(item.percent != undefined) {
				// This is a meter type item.

				g.div = document.createElement('div');
				let label = document.createElement('label');
				label.setAttribute("for",g.id);
				let meter = document.createElement('meter');
				meter.id = g.id;
				meter.min = 0;
				meter.low = 0.25;
				meter.high = 0.75;
				meter.optimum = 1.0;
				meter.max = 1.0;

				g.div.appendChild(meter);
				g.div.appendChild(label);

				this.mydiv.appendChild(g.div);
				meter.value = item.percent;
				meter.innerText = item.val;
				label.innerText = `${displayname}: ${item.val}`;

			} else {
				// This is a rangeless type item.

				if(this.showRangeless == true) {
					let value = item.val;
					if ((typeof(value) == 'string') ||
						(typeof(value) == 'number') ||
						(typeof(value) == 'boolean') 
					) {
						g.div = document.createElement('div');
						let label = document.createElement('label');
						g.div.appendChild(label);
						this.mydiv.appendChild(g.div);
						label.innerText = `${displayname}: ${item.val}`;
					}
				}
			}
		}


		if(Object.keys(this.meters).length > 0) {
			if ((this.isopen == false) ||
				(this.mydiv.getBoundingClientRect(this.mydiv).height != lastheight) 
			) {
				this.open();
			}
		} else {
			this.close();
		}
	}

	// make the vitalsbar appear.
	open() {
		this.mydiv.style.display= 
			getComputedStyle(document.documentElement).getPropertyValue('--vitalsbar-open-display');
		document.documentElement.style.setProperty('--vitalsbar-offsetHeight', `${this.mydiv.offsetHeight}px`);
		this.lociterm.fitAddon.fit();
		this.lociterm.onWindowResize();
		this.isopen = true;

	}

	// make the vitalsbar go away
	close() {
		this.meters = {};
		this.vitals = undefined;
		this.mydiv.style.display=
			getComputedStyle(document.documentElement).getPropertyValue('--vitalsbar-close-display');
		this.mydiv.style.opacity = "";
		document.documentElement.style.setProperty('--vitalsbar-offsetHeight', `${this.mydiv.offsetHeight}px`);
		this.lociterm.fitAddon.fit();
		this.lociterm.onWindowResize();

		this.isopen = false;
	}

	// Now its time for a config window...
	create_prefs(winid="sys_gmcp_char_prefs") {

		let l;

		let handle = this.mh.create_generic_live_window(
			winid,
			"GMCP Char.Vitals",
			// on open
			()=> this.create_prefs(winid), // required fn pointer back to this function.
			// on close
			""
		);
		if(handle.wait) {
			return(handle.overlay);
		}

		this.authbox = undefined;
		this.update_prefs(winid,handle.content);
		return(handle.overlay);
	}

	update_prefs(winid="sys_gmcp_char_prefs",content) {

		let win;
		let l;
		let menuname = winid;

		if(content !== undefined) {
			win = content;
		} else {
			win = doucment.getElementById(`${winid}_content`);
			if(win === null) {
				return;  // noplace to update.
			}
		}

		// Clear the contents of the window.
		while(win.children[0] != undefined) {
			win.children[0].remove();
		}
		win.innerText = "";

		// enabled
		l = this.mh.create_generic_checkbox(
			`${menuname}_enabled`,
			"Enabled",
			this.lociterm.pref.get("vitals.enabled"),
			((e)=>{
				this.lociterm.pref.set("vitals.enabled",e.srcElement.checked);
			})
		);
		content.appendChild(l);

		// show uncommon
		l = this.mh.create_generic_checkbox(
			`${menuname}_showUncommon`,
			"Non-Standard Vitals",
			this.lociterm.pref.get("vitals.showUncommon"),
			((e)=>{
				this.lociterm.pref.set("vitals.showUncommon",e.srcElement.checked);
			})
		);
		content.appendChild(l);

		// show rangeless
		l = this.mh.create_generic_checkbox(
			`${menuname}_showRangeless`,
			"Text Vitals",
			this.lociterm.pref.get("vitals.showRangeless"),
			((e)=>{
				this.lociterm.pref.set("vitals.showRangeless",e.srcElement.checked);
			})
		);
		content.appendChild(l);

		return(content);
	}

	serializeSave(id=this.mydiv.id) {
		if(this.vitals != undefined) {
			sessionStorage.setItem(`${id}_vitals`,JSON.stringify(this.vitals));
		}
	}

	serializeRestore(id=this.mydiv.id) {
		let vits = sessionStorage.getItem(`${id}_vitals`);
		sessionStorage.removeItem(`${id}_vitals`);
		if(vits == "undefined" || vits == null) {
			return;
		}

		this.vitals = JSON.parse(vits);
		if(this.vitals != null) {
			this.update(this.vitals);
		}
	}

}

export { VitalsBar };
