// nerfbar.js - pitiful line mode support
// Created: Mon 26 Dec 2022 11:55:45 PM EST
// $Id: nerfbar.js,v 1.8 2024/12/06 04:59:51 malakai Exp $

// Copyright © 2023 Jeff Jahr <malakai@jeffrika.com>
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
// Eventually, this may become a "line mode editor" option for the web client.
// Right now it is a simple work in progress.

const MODIFIER_KEYS = new Set([
	"Control",
	"Alt",
	"Shift",
	"Meta",
	"AltGraph",
	"CapsLock",
	"NumLock",
	"ScrollLock"
]);

class NerfBar {

	constructor(lociterm,elementid) {

		this.historybuf = [];
		this.historyoffset = 0;
		this.historymax = 25;
		this.hiddenMode = false;

		this.lociterm = lociterm;
		if ((this.mydiv = document.getElementById(elementid)) == undefined) {
			this.mydiv.id='elementid';
			this.lociterm.mydiv.appendChild(this.mydiv);
		}
		this.mydiv.classList.add('nerfbar');
		this.mydiv.setAttribute("aria-label","Line Input Bar");
		this.focuselement = "";
		this.revealbtn = "";
		this.create_nerfbar();
		document.documentElement.style.setProperty(
			'--nerfbar-offsetHeight', 
			`${this.mydiv.offsetHeight}px`
		);
		this.setHiddenMode(this.hiddenMode);
	}

	// Add the NerfBar definition to the DOM.
	create_nerfbar() {
		let box = this.mydiv;
		let label;
		let input;
		let sendkey;
		let tabkey;
		let btn;

		// input used to be an <input type="text"> but making it into a
		// textarea seemed to work better across different mobile platforms.
		input = document.createElement('textarea');
		input.setAttribute("name","nerfinput");

		// Autocapitalize is annoying in a cli input, so turn it off. However,
		// some on screen keyboards don't respect the autocapitalize directive,
		// so there is an additional nerfbar setting 'decaptialize' that always
		// downcases the first letter of the line before it is sent, and is on
		// by default.
		input.setAttribute("autocapitalize","off");

		// Autocomplete should allow word completion and learning on certain
		// IME's, although the behavior seems inconsistent between Android
		// versions.  Note that the option is turned to 'current-password'
		// whenever the nerfbar is hidden, to try and keep them from adding a
		// password to the dictionary.
		input.setAttribute("autocomplete","on");

		// spellcheck says it is ok to underline mis-spelled words.
		input.setAttribute("spellcheck","true");

		// Safari and other apple products are supposed to respect autocorrect.
		// Nobody likes stupid autocorrect, especially when typing commands
		// into a line interface.
		input.setAttribute("autocorrect","off");

		// Get the aria labels set.
		input.setAttribute("aria-label","Line Mode Input");
		input.setAttribute("aria-multiline","false");
		input.setAttribute("rows","1");

		//
		input.placeholder = "Enter a command...";
		input.id = "nerfinput";

		this.focuselement = input;

		// this catches paste inputs, and ime changes.
		input.oninput = ((e)=> {
			this.lociterm.gmcp.mod("LociClihelper").update(e.srcElement.value);
		});

		input.onfocus = ((e)=> {
			// e.srcElement.classList.remove('nerfbarblur');
			this.lociterm.menuhandler.lastFocusedBoxButton = undefined;
			this.lociterm.menuhandler.done();
		});

		input.onblur = ((e)=> {
			// e.srcElement.classList.add('nerfbarblur');
		});

		// you might think that you could simply force decapitalization of the
		// first letter with an oninput handler, but you would be wrong.  It
		// breaks speech to text.  😒
		// input.oninput = ((e)=> { blah blah blah });

		// This is the primary command dispatch routing for the nerfbar.  You
		// want to process the text in the nerfbar element, you inject an enter
		// key event.
		input.onkeydown = ((e)=>{

			if((e.code == "Enter") || (e.keyCode == 13)) {
				// e.keyCode==13 works in android IME.  e.code=="Enter" does not.

				// force decaptialization 
				if( (this.hiddenMode != true) &&
					(this.lociterm.pref.get("nerf.decapitalize") !== false)
				) {
					let cmd = e.srcElement.value;
					e.srcElement.value = cmd.charAt(0).toLowerCase() + cmd.slice(1);
				}

				// add the otherwise unmodified value into the history
				this.history_add(e.srcElement.value);

				let line = this.preparse(e.srcElement.value)

				// This brief focus to the terminal, followed by a steal back
				// is to trigger the terminals onBlur() registrations,
				// specifially to clear out the xterm.js
				// AccessibilityMananger's live-area div, so that it can take
				// new fresh input for a screen reader.  If there was a method
				// provided by xterm.js for it, we'd do that, but there is not.
				// So this.
				let active = document.activeElement;
				this.lociterm.terminal.focus();
				active.focus();
				//
				this.lociterm.paste(line+"\n");
				if (this.lociterm.pref.get("nerf.keepCommandSelected")) {
					// Don't use e.srcElement.select() here.  It tries to mess
					// with the focus() activeElement, which cauases problems
					// with the virtualKeyboard.
					e.srcElement.selectionStart = 0;
					e.srcElement.selectionEnd = e.srcElement.value.length;
				} else {
					e.srcElement.value = "";
				}
				this.lociterm.gmcp.mod("LociClihelper").update();
				e.preventDefault();
			} else if ((e.key === "r" || e.key === "R") && e.altKey === true) {
				// Alt+R: Fast Reconnect from NerfBar
				this.lociterm.disconnect("remoteRestart");
				e.preventDefault();
				return;
			} else if((e.code == "ArrowUp") || (e.keyCode == 38)) {
				// ArrowUp = 38
				if(this.lociterm.gmcp.mod("LociClihelper").serverHistoryEnabled()) {
					this.lociterm.gmcp.mod("LociClihelper").sendComplete(undefined,-1,"historyUp");
				} else {
					e.srcElement.value = this.history_roll(1);
				}
				// this.focus();
				e.preventDefault();
			} else if((e.code == "ArrowDown") || (e.keyCode == 40)) {
				// ArrowDown = 40
				if(this.lociterm.gmcp.mod("LociClihelper").serverHistoryEnabled()) {
					this.lociterm.gmcp.mod("LociClihelper").sendComplete(undefined,-1,"historyDown");
				} else {
					e.srcElement.value = this.history_roll(-1);
				}
				// this.focus();
				e.preventDefault();
			} else if( ((e.code == "KeyM") && (e.ctrlKey === true)) || ((e.code == "F6") && (e.ctrlKey === true))) { 
				this.lociterm.menuhandler.focusMainMenu();
			} else if((e.code == "PageUp")) {
				if (e.shiftKey === true) {
					if (e.ctrlKey === true) {
						this.lociterm.terminal.scrollLines(-1);
					} else {
						this.lociterm.terminal.scrollPages(-1);
					}
					e.preventDefault();
				}
			} else if((e.code == "PageDown")) {
				if (e.shiftKey === true) {
					if (e.ctrlKey === true) {
						this.lociterm.terminal.scrollLines(1);
					} else {
						this.lociterm.terminal.scrollPages(1);
					}
					e.preventDefault();
				}
			} else if((e.code == "Tab")) {
				let action;
				if (e.shiftKey === true) {
					action = "suggest"
				} else {
					action = "complete"
				}
				this.lociterm.gmcp.mod("LociClihelper").sendComplete(
					e.srcElement.value,
					e.srcElement.selectionStart,
					action
				);
				e.preventDefault();
			} else {
				// if this wasn't a bare modifier key, run the update at the
				// next event update loop, after the value in the nerfbar has
				// updated.
				if(!MODIFIER_KEYS.has(e.key)) {
					setTimeout( ()=>{
						this.lociterm.gmcp.mod("LociClihelper").update(e.srcElement.value);
					},0);
				}
			}
		});

		// History up button
		sendkey = document.createElement('div');
		sendkey.classList.add('nerfbutton','history-nav');
		sendkey.setAttribute("type","button");
		sendkey.setAttribute("aria-label","History Up");
		sendkey.setAttribute("role","button");
		sendkey.setAttribute("aria-hidden","true");
		sendkey.onclick = ((e)=>{
			const kev = new KeyboardEvent('keydown', {
				key: 'ArrowUp',
				code: 'ArrowUp',
				which: 38,
				keyCode: 38
			});
			input.dispatchEvent(kev);
			e.preventDefault();
			// this.focus();
		});
		sendkey.innerText = "▲";
		box.appendChild(sendkey);

		// History down button
		sendkey = document.createElement('div');
		sendkey.classList.add('nerfbutton','history-nav');
		sendkey.setAttribute("type","button");
		sendkey.setAttribute("aria-label","History Down");
		sendkey.setAttribute("aria-hidden","true");
		sendkey.setAttribute("role","button");
		sendkey.onclick = ((e)=>{
			const kev = new KeyboardEvent('keydown', {
				key: 'ArrowDown',
				code: 'ArrowDown',
				which: 40,
				keyCode: 40
			});
			input.dispatchEvent(kev);
			e.preventDefault();
			// this.focus();
		});
		sendkey.innerText = "▼";
		box.appendChild(sendkey);

		// Now append the input.
		box.appendChild(input);

		// password reveal button
		btn = document.createElement('div');
		btn.classList.add('nerfbutton');
		btn.setAttribute("type","button");
		btn.setAttribute("role","button");
		btn.setAttribute("aria-hidden","true");
		btn.style.display = "none";
		btn.onclick = ((e)=>{ this.setHiddenMode(false); });
		btn.innerText = "👁︎";
		box.appendChild(btn);
		this.revealbtn = btn;

		// wordstack paste button
		btn = document.createElement('div');
		btn.classList.add('nerfbutton','wordstack-btn');
		btn.setAttribute("type","button");
		btn.setAttribute("aria-label","Open Wordstack");
		btn.setAttribute("role","button");
		btn.setAttribute("aria-hidden","true");
		btn.onclick = ((e)=>{ this.lociterm.wordstack.toggleMenu(); });
		btn.innerText = "📋︎";
		box.appendChild(btn);

		// Enter key button.
		sendkey = document.createElement('div');
		sendkey.classList.add('nerfbutton','send-btn');
		sendkey.setAttribute("aria-label","Send Command");
		sendkey.setAttribute("role","button");
		sendkey.setAttribute("aria-hidden","true");
		sendkey.onclick = ((e)=>{
			const kev = new KeyboardEvent('keydown', {
				key: 'Enter',
				code: 'Enter',
				which: 13,
				keyCode: 13
			});
			input.dispatchEvent(kev);
			e.preventDefault();
			// this.focus();
		});
		sendkey.innerText = "↵";
		box.appendChild(sendkey);

		return(box);
	}

	// make the nerfbar appear.
	open() {
		if( this.nerfstate === "active" ) return;
		this.mydiv.style.display= 
			getComputedStyle(document.documentElement).getPropertyValue('--nerfbar-open-display');
		this.nerfstate = "active";
		document.documentElement.style.setProperty('--nerfbar-offsetHeight', `${this.mydiv.offsetHeight}px`);
		this.lociterm.keyboardEnable(false);
		this.lociterm.fitAddon.fit();
		this.lociterm.onWindowResize();
	}

	// make the nerfbar DIE DIE DIE. I hate you, nerfbar.
	close() {
		if( this.nerfstate === "inactive" ) return;
		this.mydiv.style.display=
			getComputedStyle(document.documentElement).getPropertyValue('--nerfbar-close-display');
		this.nerfstate = "inactive";
		this.mydiv.style.opacity = "";
		document.documentElement.style.setProperty('--nerfbar-offsetHeight', `${this.mydiv.offsetHeight}px`);
		this.lociterm.keyboardEnable(true);
		this.lociterm.fitAddon.fit();
		this.lociterm.onWindowResize();
	}

	nofade() {
		this.mydiv.style.opacity = "1.0";
	}


	focus() {
		this.focuselement.focus();
	}

	history_add(line) {

		if(this.hiddenMode === true) {
			// don't add to the history roll if the hiddenMode is on.
			return;
		}

		let lastline = this.historybuf[this.historybuf.length -1];
		if(lastline != line) {
			this.historybuf.push(line);
			if(this.historybuf.length > this.historymax) {
				this.historybuf = this.historybuf.slice(1);
			}
		}
		this.historyoffset = this.historybuf.length;
	}

	history_roll(direction) {
		this.historyoffset -= direction;
		if(this.historyoffset >= this.historybuf.length) {
			this.historyoffset = this.historybuf.length;
		} else if(this.historyoffset < 0) {
			this.historyoffset = 0;
		}
		let ret = this.historybuf[this.historyoffset];
		if(ret == undefined) {
			this.focus();
			return("");
		} 
		return(ret);
	}

	// replace the contents of the nerfbar with data.
	replace(data,cursor=undefined) {
		this.focuselement.value = data;
		if(!cursor || (cursor < 0) || (cursor > this.focuselement.value.length)) {
			cursor = this.focuselement.value.length;
		}
		this.focuselement.setSelectionRange(cursor,cursor);
		return;
	}

	// this is called to inject data into the nerfbar, as from a menu button or
	// the wordstack.  Ensures that button/menu selections make it into the
	// nerfbar history.
	paste(data) {
		let nl = false;
		if( data.endsWith('\n') === true ) {
			// strip the \n and set the nl flag
			data = data.slice(0,-1);
			nl = true;
		}

		let t= this.focuselement;
		if(t.selectionStart != t.selectionEnd) {
			// something in that line is selected. Replace that with the data.
			// You might think that setSelectionRange() would be great here,
			// but it wants to mess with focus() of activeElement, which has
			// bad interactions with virtualKeyboard.
			t.value = 
				t.value.slice(0,t.selectionStart) +
				data +
				t.value.slice(t.selectionEnd);
		} else {
			// nothing selected, but cursor on line somewhere.  append to
			// input. 
			t.value += data;
		}
		
		// if the nl flag was set, send the nerfbar contents.
		if(nl) {
			const kev = new KeyboardEvent('keydown', {
				key: 'Enter',
				code: 'Enter',
				which: 13,
				keyCode: 13
			});
			this.focuselement.dispatchEvent(kev);
		}
	}

	setHiddenMode( mode ) {
		if( this.hiddenMode != mode ) {
			this.focuselement.value = "";
		}
			
		this.hiddenMode = mode;
		if(mode === true) {
			this.revealbtn.style.display = "flex";
			this.focuselement.placeholder = "Enter hidden text...";
			this.focuselement.classList.add('nerfbarblur');
			// prevents some IME's from integrating a password into the dict
			this.focuselement.setAttribute("autocomplete","current-password");
		} else {
			this.revealbtn.style.display = "none";
			this.focuselement.placeholder = "Enter a command...";
			this.focuselement.classList.remove('nerfbarblur');
			// allows some IME's to integrate words into the dict
			this.focuselement.setAttribute("autocomplete","on");
		}
	}

	// pre-process a line of input (presumably from the nerfbar) and modify it
	// as needed.  Added to support "command chaining" via the ; character like
	// some other clients do, because it turns out that whole families of MUDs
	// don't support this basic operation in server.  
	preparse ( cmd ) {

		let out = cmd;
		let enablepat = /(on)|(true)|(yes)/i;
		let disablepat = /(off)|(false)|(no)/i;

		// entire command is to be sent verbatim, no pre-processing.
		if (cmd[0] == "\\") {
			return(out.slice(1));
		}

		// The '#' in the first position is taken as start of a command seq.
		// You can precede it with '\' if you want to send without parsing.
		if (cmd[0] == "#") {
			let args = cmd.slice(1).split(/\s+/);
			if(args[0] == 'debug') {
				out = ""; // strip out the command.
				if(args[1] == 'esc') {
					if(enablepat.test(args[2])) {
						this.lociterm.debugESC = true;
					} else {
						this.lociterm.debugESC = false;
					}
				} else if(args[1] == 'gmcp') {
					if(disablepat.test(args[2])) {
						this.lociterm.gmcp.inlineDebug = false;
					} else {
						this.lociterm.gmcp.inlineDebug = args.slice(2);
					}
				} else if(args[1] == 'auth') {
					if(enablepat.test(args[2])) {
						this.lociterm.authmgr.debug = true;
					} else {
						this.lociterm.authmgr.debug = false;
					}
				}
			}
		}

		if( (this.hiddenMode != true) &&
			(this.lociterm.pref.get("nerf.decapitalize") !== false)
		) {
			let decap = out.charAt(0).toLowerCase() + out.slice(1);
			out = decap;
		}

		// could probably put a local alias substitution here.  Probably there
		// is whole subset of really crappy MUD servers that don't provide that
		// either.

		// could add a global 'disable' check here, and just return cmd as is.
		if(this.lociterm.pref.get("nerf.chaining") !== true ) {
			return(out);
		}

		// turn unescaped ;'s directly into newlines.
		out = out.replaceAll(";","\n");
		out = out.replaceAll("\\\n",";");
		return(out);
	}

}

export { NerfBar };
