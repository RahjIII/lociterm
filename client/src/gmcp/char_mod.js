// char_mod.js - A gmcp module for parsing the Char package
// Created: Wed Dec 30 12:28:37 PM EST 2026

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

class CharMod {

	constructor(gmcp) {
		// Get us a path back to the parent
		this.gmcp = gmcp;

		this.codeName = "CharMod";  // Required!
		this.moduleName = "Char";  // Required!
		this.moduleVersion  = "1";           // Required!
	
		// Init the module callbacks.  The m variable is the JSON object
		// corresponding to the GMCP message.  These callbacks get triggered on
		// recv of a command.
		this.gmcp.addCommandIn("char.vitals",(m)=>this.updateVitals(m));
		this.gmcp.addCommandIn("char.maxstats",(m)=>this.updateMaxstats(m));
		// You should also define any GMCP messages that this module intends to
		// send too, even if there is no callback, so that stats can count them
		// as "Known".  If there is a callback, and the callback returns false,
		// the command won't go out.
		// this.gmcp.addCommandOut("char.vitals.none");

		// storagevars.  vitals and maxstats are sent from the game.  ranged
		// contains the parsed stat/maxstats values.
		this.vitals = {};
		this.maxstats = {};

		this.ranged = [];

	}

	init() {  // Required!
		// will be called just *after* gmcp sends a Core.Supports message,
		// which MAY happen more than once.  (Consider additional calls to be a
		// re-init of the protocol.)
		this.vitals = {};
		this.maxstats = {};
		this.ranged = [];
		this.gmcp.lociterm.vitalsbar.close();
		this.gmcp.lociterm.vitalsbar.serializeRestore();
	}

	goodbye() { // Required!
		// will be called on reciept of core.goodbye. Can be used to clean up
		// any held state.
		this.vitals = {};
		this.maxstats = {};
		this.ranged = [];
		this.gmcp.lociterm.vitalsbar.close();
		this.gmcp.lociterm.vitalsbar.serializeSave();
	}

	// Functions called by gmcp.addCommand handler should go here.

	// save vitals object, and recaclate
	updateVitals(m) {
		if(typeof(m) != 'object') {
			// console.log(`bad vitals`);
			return;
		}
		this.vitals = structuredClone(m);
		this.parseVitals();
	}

	// save maxstats object, and recaclate
	updateMaxstats(m) {
		if(typeof(m) != 'object') {
			// console.log(`bad maxstats`);
			return;
		}
		this.maxstats = structuredClone(m);
		this.parseVitals();
	}


	// pull out the ranged values, calculate percentages, and update the UI.
	parseVitals() {

		this.ranged = [];

		let maxkeys = {};

		// first pass, mark any "maxes".  They won't be processed as single
		// values.
		for( const key of Object.keys(this.vitals) ) {
			if( this.vitals[`max${key}`] != undefined ) {
				maxkeys[`max${key}`] = true;
			}
			if( this.vitals[`m${key}`] != undefined ) {
				maxkeys[`m${key}`] = true;
			}
		}

		// next pass, build the widgets.
		for( const key of Object.keys(this.vitals) ) {

			if(maxkeys[key] == true) {
				continue;
			}

			let stat = {}; 
			stat.name = key;

			let maxkey = `max${key}`; // the name of the max value for the key
			let mkey = `m${key}`;     // the much lamer name of the max value for the key

			// the max value (as a number) from either this.vitals or this.maxstats.
			let maxval = Number(this.vitals[maxkey] || this.maxstats[maxkey] || this.vitals[mkey]);

			if( Number.isNaN(maxval) ) {
				stat.val = this.vitals[key];
				this.ranged.push( stat );
			} else {
				stat.val = Number(this.vitals[key]);
				if(stat.val == NaN) stat.val = 0;
				stat.max = maxval;
				stat.percent = 1.0*((stat.max!=0)?(stat.val/stat.max):(0));
				stat.percent = Math.max(0.0,stat.percent);
				stat.percent = Math.min(1.0,stat.percent);
				this.ranged.push( stat );
			}
		}

		// update the ui element.
		this.gmcp.lociterm.vitalsbar.update(this.ranged);
	}

	// Good Luck!  -jsj
}

export { CharMod };
