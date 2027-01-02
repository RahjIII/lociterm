// loci_clihelper.js - Lociterm Clihelper Event handler
// Created Fri Dec  4 03:07:17 PM EST 2026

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

class LociClihelper {

	constructor(gmcp) {
		// Get us a path back to the parent
		this.gmcp = gmcp;

		this.codeName = "LociClihelper";  // Required!
		this.moduleName = "Loci.Clihelper";  // Required!
		this.moduleVersion  = "1";           // Required!
	
		// Init the module callbacks.  The m variable is the JSON object
		// corresponding to the GMCP message.
		this.gmcp.addCommandIn("Loci.Clihelper.Config",(m)=>this.gotConfigure(m));
		this.gmcp.addCommandIn("Loci.Clihelper.Replace",(m)=>this.gotReplace(m));
		this.gmcp.addCommandIn("Loci.Clihelper.Typing",(m)=>this.gotTyping(m));
		// These messages are sent by client
		this.gmcp.addCommandOut("Loci.Clihelper.Config");
		this.gmcp.addCommandOut("Loci.Clihelper.Complete");
		this.gmcp.addCommandOut("Loci.Clihelper.Typing");

		// varables

		this.enabled = false;
		// configuration parameters sent by the server.
		this.default_config = {
			complete: true,   // Send tab-completion events to server
			history:  true,   // Send cli history events to server
			start:    true,  // Send a start message as soon as possible, on first charcter
			after:    5.0,    // withhold all active/pause reports until 'after' seconds of typing
			active:   true,  // Send active reports when typing has occured.
			context:  2,      // include this many words of context in active report
			every:    1.0,    // send an active report every seconds while typing
			pause:    true,  // send a single pause report when typing is idle
			idle:     1.0,    // pause report is sent after idle seconds
			stop:     true,  // send a report when typing has been submitted
			announce: true    // Client will announce recieved typing notifications
		};
		this.config = structuredClone(this.default_config);
		this.typingSeen = "";
		this.typingSent = 0;
		this.typingStarted = 0;
		this.pauseid = undefined;
	}

	init() {  // Required!
		// will be called just *after* gmcp sends a Core.Supports message,
		// which MAY happen more than once.  (Consider additional calls to be a
		// re-init of the protocol.)

		// reset to the default configuration.
		this.config = structuredClone(this.default_config);

		// protocol isn't enabled until a config message is recvd.
		this.enabled = false; 
		this.typingSeen = "";
	}

	goodbye() { // Required!
		// will be called on reciept of core.goodbye. Can be used to clean up
		// any held state.
		this.init();
	}

	// Server initiated GMCP functions go here.  (These are the functions
	// referenced by gmcp.addCommand handler.)

	// handle Loci.Clihelper.Configure message sent from server.  This is the
	// message that confirms a server supports and wishes to use the Clihelper
	// protocol.
	gotConfigure(message) {
		// Getting a config message is what enables the protocol.
		this.enabled = true;
		// apply any recognized options to my current config
		this.config.complete = message.complete ?? this.config.complete;
		this.config.history = message.history ?? this.config.history;
		this.config.start = message.start ?? this.config.start;
		this.config.after = message.after ?? this.config.after;
		this.config.active = message.active ?? this.config.active;
		this.config.every = message.every ?? this.config.every;
		this.config.pause = message.pause ?? this.config.pause;
		this.config.idle = message.idle ?? this.config.idle;
		this.config.context = message.context ?? this.config.context;
		this.config.stop = message.stop ?? this.config.stop;
		this.config.announce = message.announce ?? this.config.announce;
		// then respond with my entire updated config.
		this.gmcp.send("Loci.Clihelper.Config",this.config);
		return;
	}

	// got a replacement line for the nerfbar.  Toss out whatever is in there,
	// and substitue the line from the message.
	gotReplace(msg) {
		if(msg.suggest) {
			// handle suggestion list.
		}
		if(typeof msg?.line !== 'string') {
			return;
		}
		this.gmcp.lociterm.nerfbar.replace(msg.line,msg?.cursor);
	}

	// Recieved a typing notification from the server.  The data in the message
	// may contain server-specific values that are only known to the game's
	// custom client.  This is not an error, unknown values can be ignored.
	gotTyping(msg) {

		// Don't announce out of band if server asked us not to.
		if(this.config.announce == false ) return;

		let state = msg.state ?? "active";

		// make the announcement.
		if(state == "active" || state == "start" ) {
			let name = msg.from ?? "Someone";
			let text = msg.text ?? `${name} is typing…`;
			this.announce(text);
			this.unannounce(1000);
		}

		// withdraw the announcement immediately.
		if( (state == "stop") || (state == "pause") ) {
			this.unannounce(0);
		}
	}

	// render a typing anouncement to the screen
	announce(msg) {
		if(!this.config.announce) return;

		if( this.gmcp.lociterm.pref.get("ui.showTypingAnnouncements") == false ) {
			return;
		}

		// this announces it in-line like an mcmp caption.
		// this.gmcp.lociterm.terminal.writeln(`〖${msg}〗`);

		// get rid of any existing typing popup.
		if(this.typingpopup) {
			this.typingpopup.remove();
			this.typingpopup = undefined;
			clearTimeout(this.typingpopup_ev);
		}

		// create a fresh typing popup.
		let popup = document.createElement('div');
		popup.classList.add('nerfbar-typing-popup');
		popup.style.position = 'absolute';
		
		let poptext = document.createElement('span');
		popup.appendChild(poptext);
		poptext.innerText = `${msg}`;
		// document.getElementById("nerfbar").appendChild(popup);
		document.getElementsByClassName("xterm-screen")[0].appendChild(popup);

		popup.style.position = "fixed";
		popup.style.bottom = "var(--nerfbar-offsetHeight)";
		popup.style.right = "0px";
		popup.style.opacity = "0.75";
		this.typingpopup = popup;

	}

	// launch the removal event after ms milliseconds
	unannounce(ms) {

		/* immediate, and forced.  No animation transition. */
		if(ms == 0) {
			if(this.typingpopup) {
				this.typingpopup.remove();
				this.typingpopup = undefined;
				clearTimeout(this.typingpopup_ev);
			}
			return;
		} 

		// schedule removal.
		this.typingpopup_ev = setTimeout(()=>{ 

			// let the animation run.
			if(this.typingpopup !== undefined) {
				this.typingpopup.style.opacity = "0";
			}
			// and force it out after a longish delay.
			this.typingpopup_ev = setTimeout(this.unannounce,10000,0);

		},ms);

	}

	// Put functions to be called directly from other parts of lociterm here.
	// The index of the module is the class name of this module.  The calling
	// convention looks like:
	// 
	//    lociterm.gmcp.mod("LociClihelper").anExample("hey","you");

	// send a partial line up to the server.  possible actions are:
	// "complete" - request a tab completion (also, default if no action specified)
	// "suggest" - request tab completion suggestions
	// "historyUp" - request history substitution
	// "historyDown" - request history substitution
	sendComplete(clibuffer="",cursor=0,action=null) {
		if(this.enabled == false) return;

		let data = new Object();
		if((clibuffer != undefined)) {
			data.line = clibuffer;
		}
		if(action == "complete") {
			action = null;
		}

		// skip tab events if complete is false
		if (this.config.complete == false) {
			if( (action == null) || (action == "suggest" ) ) {
				return;
			}
		}

		// skip history events if complete is false
		if (this.config.history == false) {
			if( (action == "historyUp") || (action == "historyDown" ) ) {
				return;
			}
		}

		if(cursor >=0 ) {
			data.cursor = Math.min(cursor,data.line.length);
		}
		if(action != null) {
			data.action = action;
		}
		this.gmcp.send("Loci.Clihelper.Complete",data);
		return;
	}

	// Called whenever the nerfbar contents are changed by the user.  Checks
	// the configured timings, and may call sendTyping().  Call with undefined
	// clibuffer after sending to reset the timers.
	update(clibuffer=undefined) {

		if(this.enabled == false) return;

		let typingState = "active";

		// reset the timing. 
		if( (clibuffer == undefined)) {
			if(this.config.stop == true) {
				if(this.typingSeen != "") {
					this.sendTyping(clibuffer,"stop");
				}
			}
			this.typingSeen = "";
			this.typingStarted = 0;
			this.typingSent = 0;
			if(this.pauseid != null) {
				clearTimeout(this.pauseid);
			}
			return;
		}

		// if the player erased the line all the way, start over.
		if( (clibuffer == "") ) {
			if (this.typingSeen != "") {
				this.update();
			}
			return;
		}

		this.typingSeen = clibuffer;
	
		let now = Date.now()/1000.0;
		if(this.typingStarted == 0) {
			this.typingStarted = now;
			if(this.config.start == true) {
				this.sendTyping(clibuffer,"start");
				this.typingSent = now;
			}
		}

		if(this.config.active) {
			if( (now - this.typingStarted) >= this.config.after ) {
				if( (now - this.typingSent) >= this.config.every) {
					this.sendTyping(clibuffer,"active");
					this.typingSent = now;
				}
			}
		}


		if(this.config.pause) {
			// reschedule the 'pause' report.
			let idledelay = this.config.idle;
			if( (now - this.typingStarted) < this.config.after ) {
				idledelay = this.config.after - (now - this.typingStarted);
			}

			clearTimeout(this.pauseid);
			this.pauseid = setTimeout(
				() => { 
					this.sendTyping(clibuffer,"pause");
				},idledelay * 1000 
			);
		}

	}

	// Valid states are ["active","pause","start","stop"]
	sendTyping(clibuffer="",state="active") {
		
		if(this.enabled == false) return;

		let data = new Object();
		data.state = state;
		if( (typeof(this.config.context) == 'number') &&
			(this.config.context > -1)
		) {
			data.context = clibuffer.split(/\s+/).slice(0,this.config.context).join(' ');
			if(data.context == "") {
				delete data.context;
			}
		}
		this.gmcp.send("Loci.Clihelper.Typing",data);
		return;
	}

	serverHistoryEnabled() {
		if( (this.enabled == true) &&
			(this.config.hisotry == true)
		) {
			return(true);
		}
		return(false);
	}

	// Good Luck!  -jsj
}

export { LociClihelper };
