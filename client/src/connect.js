// connect.js - direct connection window
// Created: Mon Aug  5 08:54:28 AM EDT 2024
// $Id: connect.js,v 1.10 2024/11/26 05:33:09 malakai Exp $

// Copyright © 2024 Jeff Jahr <malakai@jeffrika.com>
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

import TerminalIcon from './img/bezeltermicon192.png';

class ConnectGame {

	constructor(lociterm,menuhandler) {

		this.lociterm = lociterm;
		this.menuhandler = menuhandler;
		this.elementid = "";
		this.endpoint = "telnet://localhost:4000/";
		this.hostname = "localhost";
		this.port = "4000";
		this.ssl = false;
		this.wants_to_select = false;
		this.gamelist = [];
		this.aboutgame = undefined;
		this.searchTimeout = undefined;
		this.source = undefined;

		this.menuhandler.mydiv.appendChild(
			this.create_connect_direct("sys_connect_direct")
		);

		this.menuhandler.mydiv.appendChild(
			this.create_game_select("sys_game_select")
		);
		this.menuhandler.openHandler.set(	
			"sys_game_select", 
			() => { 
				this.wants_to_select = true;
				this.lociterm.requestGameList(); 
			}
		);

		this.menuhandler.mydiv.appendChild(
			this.create_game_about("sys_game_about")
		);
		this.menuhandler.openHandler.set(	
			"sys_game_about", 
			() => { 
				this.about_game_open(); 
			}
		);

	}

	generic_field(id,name="Label",onchange) {
		let div = document.createElement('div');
		div.id = id;

		let label = document.createElement('label');
		label.innerText = name;
		label.id = `${id}_label`;
		label.setAttribute("for",`${id}_input`);

		let input = document.createElement('input');
		input.id = `${id}_input`;
		input.setAttribute("name",label.id);
		input.setAttribute("type","text");
		input.setAttribute("autocapitalize","none");
		input.addEventListener('change',onchange);

		div.appendChild(label);
		div.appendChild(input);
		return(div);
	}

	generic_checkbox(id,name="Label",onchange) {
		let div = document.createElement('div');
		div.classList.add('genericcheckbox');
		div.id = id;

		let label = document.createElement('label');
		label.innerText = name;
		label.id = `${id}_label`;
		label.setAttribute("for",`${id}_checkbox`);

		let input = document.createElement('input');
		input.id = `${id}_checkbox`;
		input.setAttribute("name",label.id);
		input.setAttribute("type","checkbox");
		input.addEventListener('change',onchange);

		div.appendChild(input);
		div.appendChild(label);
		return(div);
	}

	create_connect_direct(elementid) {
		
		let l;
		let cdiv;
		let divstack = [];
		let id;
		let deets;
		let summary;

		let handle = this.menuhandler.create_generic_live_window(
			elementid,
			"Suggest & Connect",
			()=>this.create_connect_direct(elementid),
			()=> {
				this.menuhandler.done(elementid);
			} 
		);

		if(handle.wait) {
			return(handle.overlay);
		}

		this.elementid = elementid;

		let overlay = handle.overlay;
		let content = handle.content;

		cdiv = content;

		l = document.createElement('form');
		cdiv.appendChild(l);
		l.setAttribute("actions","");
		l.setAttribute("method","dialog");
		//l.classList.add('menupop');
		divstack.push(l);
		cdiv = l;

		l = document.createElement('div');
		cdiv.appendChild(l);
		l.classList.add('imgcontainer');
		divstack.push(l);
		cdiv = l;

		l = document.createElement('label');
		cdiv.appendChild(l);
		l.innerText = "💡Servers must have a non-numeric DNS hostname, and be open to the public. Suggestions for non-Telnet servers are queued for adminstrative approval, and may not be immediately available for use.";

		divstack.pop(); //imgcontainer
		cdiv = divstack[divstack.length-1];

		deets = this.menuhandler.create_generic_details(
			"TCP Host and Port",
			`${this.menuname}_entrystyle`
		);
		deets.addEventListener("toggle",
			(e) => { 
				// look at e.newState to see if "open"
			}
		);

		cdiv.appendChild(deets);
		divstack.push(cdiv);
		cdiv = deets;

		id = `${elementid}_hostname`;
		l = this.generic_field(id,"Host Name",
			((e)=>{this.hostname = e.target.value.trim() })
		);
		l.childNodes[1].value = this.hostname;
		cdiv.appendChild(l);

		// port
		id = `${elementid}_port`;
		l = this.generic_field(id,"Port Number",
			((e)=>{this.port = e.target.value.trim() })
		);
		l.childNodes[1].setAttribute("type","number");
		l.childNodes[1].value = this.port;
		cdiv.appendChild(l);
		
		// ssl
		id = `${elementid}_ssl`;
		l = this.generic_checkbox(id,"Use SSL",
			((e)=>{this.ssl = e.target.checked })
		);
		l.childNodes[1].value = this.ssl;
		cdiv.appendChild(l);

		l = document.createElement('button');
		cdiv.appendChild(l);
		l.setAttribute("type","button");
		l.innerText = "Connect";
		l.onclick = (
			()=> {
				if( (this.hostname == "") ) {
					return;
				}
				this.endpoint = "telnet";
				if(this.ssl) {
					this.enpoint+="s:";
				} else {
					this.endpoint+=":";
				}
				this.endpoint+=`//${this.hostname}`;
				if(this.port > 0 && this.port < 65535) {
					this.endpoint+=`:${this.port}`;
				}
				this.menuhandler.close(this.elementid);
				this.menuhandler.loadLogin();
				this.lociterm.resetTerm();
				this.lociterm.reconnect_key = "";
				this.lociterm.endpointConnect(this.endpoint);
			}
		);


		divstack.pop(); //imgcontainer
		cdiv = divstack[divstack.length-1];

		deets = this.menuhandler.create_generic_details(
			"WebSocket or Telnet URL",
			`${this.menuname}_entrystyle`
		);

		cdiv.appendChild(deets);
		divstack.push(cdiv);
		cdiv = deets;

		id = `${elementid}_endpoint`;
		l = this.generic_field(id,"scheme://hostname:port/path",
			((e)=>{this.endpoint = e.target.value.trim() })
		);
		l.childNodes[1].type = "url";
		l.childNodes[1].value = this.endpoint;
		cdiv.appendChild(l);

		l = document.createElement('button');
		cdiv.appendChild(l);
		l.setAttribute("type","button");
		l.innerText = "Connect";
		l.onclick = (
			()=> {
				this.hostname = undefined;
				this.port = undefined;
				this.ssl = undefined;
				this.menuhandler.close(this.elementid);
				this.menuhandler.loadLogin();
				this.lociterm.resetTerm();
				this.lociterm.reconnect_key = "";
				this.lociterm.endpointConnect(this.endpoint);
			}
		);

		divstack.pop(); //imgcontainer
		cdiv = divstack[divstack.length-1];

		this.menuhandler.openHandler.set(
			"sys_game_select", 
			() => { 
				document.getElementById(`${elementid}_hostname_input`).value = this.host;
				document.getElementById(`${elementid}_port_input`).value = this.port;
				document.getElementById(`${elementid}_ssl_checkbox`).checked = this.ssl;
			}
		);
	
		return(overlay);
	}

	create_game_select(elementid) {
		
		let l;
		let cdiv;
		let divstack = [];
		let id;
		let deets;
		let summary;

		this.elementid = elementid;

		let overlay = document.createElement('div');
		overlay.id=elementid;
		overlay.classList.add('overlay');
		divstack.push(overlay);
		cdiv = overlay;

		l = document.createElement('form');
		cdiv.appendChild(l);
		l.setAttribute("actions","");
		l.setAttribute("method","dialog");
		l.classList.add('menupop');
		divstack.push(l);
		cdiv = l;

		l = document.createElement('div');
		cdiv.appendChild(l);
		l.classList.add('imgcontainer');
		divstack.push(l);
		cdiv = l;

		l = document.createElement('span');
		cdiv.appendChild(l);
		l.onclick = (()=> {
			this.wants_to_select = false;
			this.menuhandler.done(elementid);
		} );
		l.classList.add('close');
		l.title = `Close ${elementid}`;
		l.innerText = "×";

		l = document.createElement('label');
		cdiv.appendChild(l);
		l.innerText = "Game Server";

		divstack.pop(); //imgcontainer
		cdiv = divstack[divstack.length-1];

		// ------------------- 
		
		id = `${elementid}_gamedata`;
		l = document.createElement('div');
		cdiv.appendChild(l);
		l.classList.add('gamelist');
		l.id = `${elementid}_gamelist`;
		l.classList.add('gamelist');
		l.innerText = "(Nothing yet...)";

		let legend = document.createElement('div');
		{
			let deets = document.createElement('details');
			legend.appendChild(deets)
			let summary = document.createElement('summary');
			summary.innerText = "Legend";
			deets.appendChild(summary);
			let ul = document.createElement('ul');
			deets.appendChild(ul);
			let data = new Array;
			data.push("📌 LociTerm Default");
			data.push("✅ Connected");
			data.push("🔥 Recently Updated");
			data.push("🔐 Uses Encryption");
			data.push("🔎 Not Encrypted");
			data.push("🕸️ Uses WebSocket Telnet");

			data.forEach( (v,i,a) => {
				let li = document.createElement('li');
				ul.appendChild(li);
				li.innerText = v;
			});
		}
		cdiv.appendChild(legend);

		// Search bar.
		id = `${elementid}_search`;
		l = this.generic_field(id,"Search",
			((e)=>{
				this.doSearchInput(e.target.value);
			})
		);
		l.childNodes[1].value = "";
		//l.childNodes[1].addEventListener("input",this.onSearchInput(l.childNodes[1].value));
		l.childNodes[1].oninput = (e)=>{this.onSearchInput(e);}
		cdiv.appendChild(l);


		l = document.createElement('button');
		cdiv.appendChild(l);
		l.id = `${elementid}_suggest`;
		l.setAttribute("type","button");
		l.innerText = "Suggest New";
		l.onclick = (
			()=> {
				this.menuhandler.close(this.elementid);
				this.menuhandler.open("sys_connect_direct");
				this.wants_to_select = false;
			}
		);

		return(overlay);
	}

	// update the list of games in the UI.
	update_game_select(gamedata) {

		let gdiv = document.getElementById("sys_game_select_gamelist");
		// Delete all of the items, we're replacing them with what's in the
		// gamedata object.
		gdiv.innerText = "";
		while(gdiv.children[0] != undefined) {
			gdiv.children[0].remove();
		}

		// ...if there's anything there, that is.
		if( (gamedata == undefined) || 
			(gamedata == {} )
		) {
			gdiv.innerText = "(Nothing yet...)";
			return;
		}

		if(gamedata.servers) {
			this.gamelist = gamedata.servers;
		}

		let table  = document.createElement('table');
		
		// Could apply a header if you wanted.
		// let thead = document.createElement('thead');
		// table.appendChild(thead);

		let tbody = document.createElement('tbody');
		table.appendChild(tbody);

		let game;

		if(gamedata.servers.length > 0) {
			for (let idx=0; idx<gamedata.servers.length; idx=idx +1) {
				game = gamedata.servers[idx];
				let row  = document.createElement('tr');
				let data;

				// what do do when a row is clicked? 
				// open the verbose description.
				row.onclick = (() => this.about_gamerow(idx));

				tbody.appendChild(row);

				data  = document.createElement('td');
				data.innerText = "";
				if( (this.enpoint == game.endpoint) ) {
					// This is the game we're connected to.
					data.innerText += "✅";
				}
				if(game.default_game == 1) {
					// This is a default game.
					data.innerText += "📌";
				}
				if((game.updated == 1)) {
					// Server says recently changed mssp data
					// data.innerText += "🌱";
					data.innerText += "🔥";
				} 
				if( (game.endpoint.startsWith("telnets:")) ||
					(game.endpoint.startsWith("wss:")) 
				) {
					// This is in SSL game.
					data.innerText += "🔐";
				} else {
					// This is an unencrypted game.
					data.innerText += "🔎";
				}
				if( (game.endpoint.startsWith("ws:")) ||
					(game.endpoint.startsWith("wss:"))
				) {
					// This is a websocket game
					data.innerText += "🕸️";
				}

				row.appendChild(data);

				data  = document.createElement('td');
				if(game.name && (game.name != "")) {
					data.innerText = game.name;
				} else {
					try {	
						const endpoint = new URL(game.endpoint);
						data.innerText = `${endpoint.hostname}`;
					} catch {
						data.innerText = `(Unknown)`;
					}
					data.style.fontStyle = 'italic';
				}
				if(game.default_game == 1) {
					data.style.fontWeight = 'bold';
				}
				row.appendChild(data);
			}
		} else {
			// nothing found
			let row  = document.createElement('tr');
			let data  = document.createElement('td');
			data.innerText = "💭";
			row.appendChild(data);
			data  = document.createElement('td');
			data.innerText = "(Nothing Found...)";
			row.appendChild(data);
			tbody.appendChild(row);
		}

		// Could apply a footer if you wanted.
		// let tfoot = document.createElement('tfoot');
		// table.appendChild(tfoot);

		let searchterm = document.getElementById("sys_game_select_search_input");
		let searchlabel = document.getElementById("sys_game_select_search_label");
		if(searchterm.value.trim() != "") {
			searchlabel.innerText = `Search found ${gamedata.servers.length}`;
		} else {
			searchlabel.innerText = `Search`;
		}

		gdiv.appendChild(table);

		if(gamedata.suggestions !== undefined) {
			let sugdiv = document.getElementById("sys_game_select_suggest");
			if(gamedata.suggestions == 0) {
				sugdiv.style.display = "none";
			} else {
				sugdiv.style.display = "unset";
			}
		}
		return;
	}

	// Connect to the game stored in the this.gamelist by number.
	about_gamerow(rownumber) {
		let game = this.gamelist[rownumber];
		this.wants_to_select = false;
		this.menuhandler.open("sys_game_about");
		this.aboutgame = undefined;
		this.update_game_about(game);  // give it what you've already got.
		this.lociterm.requestGameInfo(game);
	}

	about_game_open() {
		if(this.aboutgame == undefined) {
			let req = new Object;
			try {
				req.endpoint = this.endpoint;
				this.lociterm.requestGameInfo(req);
				this.aboutgame = -1;
			} catch {
				// oh well.  can't do it, can't do it.
			}
		}
	}

	create_game_about(elementid) {
		
		let l;
		let cdiv;
		let divstack = [];
		let id;
		let deets;
		let summary;

		this.elementid = elementid;

		let divs = this.menuhandler.create_generic_window(
			elementid,
			"",
			(()=> {
				this.wants_to_select = false;
				this.menuhandler.done(elementid);
			})
		);
		let overlay = divs[0];
		let content = divs[1];

		cdiv = content;
		cdiv.classList.add('gameabout');

		l = document.createElement('form');
		cdiv.appendChild(l);
		l.setAttribute("actions","");
		l.setAttribute("method","dialog");
		l.classList.add('gameabout');
		divstack.push(l);
		cdiv = l;

		l = document.createElement('div');
		cdiv.appendChild(l);
		l.classList.add('imgcontainer');
		l.id = `${elementid}_imgcontainer`;
		divstack.push(l);
		cdiv = l;


		divstack.pop(); //imgcontainer
		cdiv = divstack[divstack.length-1];

		// ------------------- 
		
		l = document.createElement('div');
		cdiv.appendChild(l);
		l.classList.add('gameabout');
		l.id = `${elementid}_gameabout`;
		l.innerText = "(Nothing yet...)";

//		l = document.createElement('button');
//		cdiv.appendChild(l);
//		l.id = `${elementid}_connect`;
//		l.setAttribute("type","submit");
//		l.innerText = "Connect";
//		l.onclick = (
//			()=> {
//				this.menuhandler.close('sys_game_about');
//			}
//		);

		return(overlay);
	}

	update_game_about(game) {

		let l;
		let t;
		let cdiv;
		let divstack = [];
		let deets;

		if((game == undefined) || (game == {})) {
			return;
		}

		let mssp = {};
		if(game.mssp) {
			if( typeof(game.mssp) != "object" ) {
				try { mssp = JSON.parse(game.mssp) } catch { mssp = {} };
			} else {
				mssp = game.mssp;
			}
		}

		// For our purposes, we don't need any of the remaining array values in
		// mssp.  If one of the mssp values is multivariate, discard all but
		// the last value in the array (the most important value, according to
		// MSSP specs.) (this also means I don't have to re-write any of the
		// code that follows this block, after adding mssp arrays to the mssp
		// data.  -jsj)
		for (const [key,val] of Object.entries(mssp)) {
			if (typeof(val) == "object") {
				mssp[key] = mssp[key].at(-1);
			}
		}

		let id = "sys_game_about";
		cdiv = document.getElementById(`${id}_imgcontainer`);

		cdiv.innerText = "";
		while(cdiv.children[0] != undefined) {
			cdiv.children[0].remove();
		}

		l = document.createElement('figure');
		cdiv.appendChild(l);
		divstack.push(l);
		cdiv = l;

		l = document.createElement('img');
		l.classList.add('siteicon');
		if(game.icon) {
			l.src = game.icon;
		} else {
			l.src = TerminalIcon ;
		}
		l.onerror = ((e)=>{ e.currentTarget.onerror=null; e.currentTarget.src = TerminalIcon; });
		cdiv.appendChild(l);

		l = document.createElement('figcaption');
		l.classList.add('gamename');
		if(game.name && (game.name != "") ) {
			l.innerText = `${game.name}`;
		} else  {
			try {
				const endpoint = new URL(game.endpoint);
				l.innerText = `${endpoint.hostname}`;
			} catch {
				l.innerText = `(Unknown)`;
			}
		}

		cdiv.appendChild(l);

		divstack.pop(); 
		cdiv = divstack[divstack.length-1];

		cdiv = document.getElementById(`${id}_gameabout`);
		// Delete all of the items, we're replacing them with what's in the
		// gamedata object.
		cdiv.innerText = "";
		while(cdiv.children[0] != undefined) {
			cdiv.children[0].remove();
		}

		// ADD one for this is the default game.

		l = document.createElement('div');
		l.id = `${id}_description`;
		cdiv.appendChild(l);

		// type of game
		let mssptext = "";

		if(mssp.GAMESYSTEM && (mssp.GAMESYSTEM.toLowerCase() !== "none")) {
			mssptext += ` ${mssp.GAMESYSTEM}`;
		}
		if(mssp.GAMEPLAY && (mssp.GAMEPLAY.toLowerCase() !== "none")) {
			mssptext += ` ${mssp.GAMEPLAY}`;
		}

		if(mssp.GENRE && mssp.SUBGENRE) {
			mssptext += ` ${mssp.GENRE} / ${mssp.SUBGENRE}`;
		} else if(mssp.GENRE) {
			mssptext += ` ${mssp.GENRE}`;
		} else if(mssp.SUBGENRE) {
			mssptext += ` ${mssp.SUBGENRE}`;
		}

		if(mssp.LANGUAGE) {
			mssptext += ` ${mssp.LANGUAGE} Speaking Server`;
		}

		if(mssp.LOCATION) {
			mssptext += ` located in ${mssp.LOCATION}`;
		}

		if(mssptext !== "") {
			mssptext += `. `;
		}
		l.innerText += mssptext;
	
		// FAMILY and CODEBASE
		if(mssp.FAMILY || mssp.CODEBASE) {
			mssptext = " Runs";
			if(mssp.FAMILY) {
				mssptext += ` ${mssp.FAMILY}`;
			}
			if(mssp.CODEBASE) {
				mssptext += ` ${mssp.CODEBASE}`;
			}
			mssptext += `. `;
			l.innerText += mssptext;
		}


		if( (!game.ssl) &&
			(mssp.SSL) &&
			(mssp.SSL > 1)
		) {
			mssptext = ` Supports Telnet SSL on port ${mssp.SSL}. `;
			l.innerText += mssptext;
		}

		if(mssp.CREATED) {
			let now = new Date().getFullYear();
			let years = now - mssp.CREATED;
			if( years > 1 ) {
				l.innerText += ` Online for ${years} years.`;
			}
		}

		// Age warning
		if( mssp["MINIMUM AGE"] > 4 ) {
			l.innerText += ` For players age ${mssp["MINIMUM AGE"]} or older.`;
		}


		if(mssp.DESCRIPTION) {
			l = document.createElement('div');
			l.innerText = `${mssp.DESCRIPTION}`;
			cdiv.appendChild(l);
		}
		
		if(mssp.WEBSITE) {
			l = this.connect_link("Website",mssp.WEBSITE,"");
			cdiv.appendChild(l);
		}

		if(mssp.CONTACT) {
			l = this.connect_link("Contact",`mailto:${mssp.CONTACT}`,mssp.CONTACT);
			cdiv.appendChild(l);
		}

		if(mssp.DISCORD) {
			l = this.connect_link("Discord",mssp.DISCORD,"");
			cdiv.appendChild(l);
		}

		// Lociterm: share link
		if(game.endpoint) {
			let epenc = encodeURIComponent(game.endpoint);
			let locihref = `${document.location.origin}${document.location.pathname}?endpoint=${epenc}`
			l = this.connect_link("LociTerm",locihref,"");
			cdiv.appendChild(l);
		}

		// endpoint selector
		if(game.locators) {
			let optionList = [];
			game.locators.forEach(
				(x)=> {
					let l = x;
					if ( x.startsWith("telnets:") ) {
						l = "🔐"+x;
					} else if ( x.startsWith("telnet:") ) {
						l = "🔎"+x;
					} else if ( x.startsWith("wss:") ) {
						l = "🔐🕸️"+x;
					} else if ( x.startsWith("wss:") ) {
						l = "🔎🕸️"+x;
					}
					optionList.push({name: x, label: l})
				}
			);

			// if the currently connected game is in the list, make that the
			// default.  Otherwise, default is the first in the enpoinst list.
			let epdefault = game.locators.findIndex(
				(x)=>x == this.lociterm.reconnect_key.endpoint
			);
			if(epdefault < 0) {
				epdefault = 0;
			}

			// FIXME get the opener right.
			deets = this.menuhandler.create_generic_selector(
				`${id}_locators`,
				`Connect To:`,
				optionList,
				epdefault,
				((e)=>{})
			);

			cdiv.appendChild(deets);

			l = document.createElement('button');
			l.id = `${id}_connect`;
			l.setAttribute("type","button");
			l.innerText = "Connect";
			l.onclick = (
				()=> {
					let epidx = document.getElementById(`${id}_locators`).value;
					this.menuhandler.done();
					this.endpoint = game.locators[epidx];
					//this.menuhandler.voidLoginAutologin();
					this.menuhandler.loadLogin();
					this.lociterm.resetTerm();
					this.lociterm.reconnect_key = "";
					this.lociterm.endpointConnect(this.endpoint);
				}
			);
			deets.appendChild(l);

		}

		divstack.pop(); 
		cdiv = divstack[divstack.length-1];

		return;
	}


	// Create a div with a titled link in it.
	connect_link( name, href, text="" ) {

		if( text === "" ) {
			if(href.length > 28) {
				text = href.substr(0,26);
				text += " …";
			} else {
				text = href;
			}
		}

		let cdiv = document.createElement('div');
		cdiv.classList.add('stdlink');
		//let t = document.createTextNode(name);
		let t = document.createElement("label");
		t.innerText = name+":";
		t.classList.add('stdlink');
		cdiv.appendChild(t);
		let l = document.createElement('a');
		l.classList.add('stdlink');
		l.href = href;
		l.target = "_blank";
		l.innerText = text;

		cdiv.appendChild(l);
		return(cdiv);

	}

	onSearchInput(e) {
		clearTimeout(this.searchTimeout); 
		let val = e.target.value;
		this.searchTimeout = setTimeout(() => this.doSearchInput(val) , 500.0); 
	}

	doSearchInput(val) {
		val = val.trim();
		this.lociterm.requestGameList(val);
	}

}

export { ConnectGame };
