// authmgr.js - Credentials manager
// Created: Sat Jul  4 04:20:16 PM EDT 2026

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

import * as ObjDeep from './objdeep.js';
import TerminalIcon from './img/bezeltermicon192.png';

class AuthMgr {

	constructor(lociterm,dbname="authmgr") {

		this.lociterm = lociterm;
		this.mh = undefined;
		this.dbname = dbname;
		this.Storage = localStorage;
		this.autologin = true;

		this.db = new Object;

		this.endpoint = undefined;

		this.debug = false;

		this.exampledb = {
			endpoint: {
				enabled: true,
				icon: "url for endpoint site icon",
				last: "last used timestamp (for sorting)",
				creds: [
					{
						account: "required, primary key",
						name: "only used for display, derived from account",
						password: "not required, ui may entered and changed",
						provider: "not required, not ui editable",
						token: "not required, ui may delete",
						last: "not required, last login time"
					}
				]
			}
		}

	}

	Init() {
		this.mh = this.lociterm.menuhandler;
		this.load();
		this.mh.mydiv.appendChild(this.create_authbox());
	}

	// always returns a copy of the auth data in the 0'th credlist item, or
	// undefined if nothing is stored.
	getAuth() {
		let ep = this.getConnectedEndpoint();
		let enabled = this.db[ep]?.enabled;
		if(enabled !== true) {
			return( { disabled: true } );
		}
		return(this.#getAuth(ep,undefined));
	}
	
	// replaces some parameters of the 0'th auth parameter with values from
	// auth. If there is no 0'th, its added.
	updateAuth(auth) {
		return(this.#updateAuth(this.getConnectedEndpoint(),auth));
	}

	authRejected(msg) {
		let ep = this.getConnectedEndpoint();
		let auth = this.getAuth();
		return(this.#forgetToken(ep,auth.account));
	}

	#forgetToken(ep,account=undefined) {
		let auth = this.#getAuth(ep,account);
		console.log(`Authmgr: deleting auth token due to reject.`);
		delete auth.token;
		this.#updateAuth(ep,auth);
		return;
	}

	updateToken(token) {

		if (token.account == undefined) {
			console.log(`Authmgr: no account for token update.`);
			return;
		}
		let auth = this.getAuth();
		if(auth.account !== token.account) {
			// This token update is for an auth record other than the default
			// login.  Possibly because it is for a new account that was just
			// created in game, or becuase the player was offered a char.login
			// password credential prompt and chose to use a different login
			// than the default that was offered.  Either set auth to an
			// existing record that matches, or insert a new auth record.
			let ep = this.getConnectedEndpoint();
			auth = this.db[ep]?.creds.find(
				(e)=>(e.account == token.account)
			);
			if(auth !== undefined) {
				console.log("Authmgr: found existing account record for token update.");
			} else {
				auth = { account: token.account };
				console.log("Authmgr: creating new record for token update.");
			}
		}

		auth.token = token.token;
		auth.provider = token.provider;
		this.updateAuth(auth);  // validate and save it.
		return;

	}

	// the private version that requires an endpoint arg and optionally an
	// account
	#getAuth(ep,account=undefined) {
		let creds = this.db[ep]?.creds;
		if(creds === undefined) {
			this.#newAuth(ep,{});
		}
		if(creds[0] === undefined) {
			creds[0] = new Object;
		}

		let idx = 0;
		if(account !== undefined) {
			idx = this.db[ep].creds.findIndex(
				(x) => ( x.account == account ) 
			);
		}
		if(idx == -1) {
			idx = 0;
		}

		let auth = creds[0];

		return(auth);
	}

	#newAuth(ep,auth) {
		if(this.db[ep] === undefined) {
			this.newEp(ep);
		}
		if(this.db[ep].creds === undefined) {
			this.db[ep].creds = new Array;
		}
		this.db[ep].creds.unshift(auth);
		this.#updateAuth(ep,auth);
	}

	// the private version that requires an endpoint arg.
	#updateAuth(ep,auth) {
		if(ep === undefined) {
			console.error(`Authmgr: update- not sure what the current endpoint is?`);
			return;
		}
		if(auth === undefined) {
			console.error(`Authmgr: update- undefined update?`);
			return;
		}
		if(auth.account == undefined) {
			console.error(`Authmgr: update- auth account undefined?`);
			return;
		}

		// if this is the first time trying to add something for an endpoint,
		// make sure the endpoint is created first.  
		if(this.db[ep] === undefined) {
			this.newEp(ep);
		}

		// Always try and update the icon value too.
		if ((this.lociterm.reconnect_key?.endpoint == ep) &&
			(this.lociterm.reconnect_key?.icon !== undefined)
		) {
			this.db[ep].icon = this.lociterm.reconnect_key.icon;
		} 
		// Hit the endpoint with a timestamp.
		this.db[ep].last = Math.floor(Date.now() / 1000);

		// is auth already in creds?  if not, add it in as something new.
		let foundidx = this.db[ep].creds.findIndex(
			(x) => ( x == auth )
		);

		let newacct = false;
		if(foundidx == -1) {
			console.log(`Authmgr: update- new auth record.`);
			this.db[ep].creds.unshift(auth);
			foundidx = 0;
			newacct = true;
		}

		// remove any disabled flag that the caller might be inadvertantly
		// passing back to us.
		if(auth.disabled !== undefined) {
			delete auth.disabled;
		}

		let charname = undefined;
		if(auth.account !== undefined) {
			charname = auth.account.split(":")[1];
		}

		auth.name = (charname || auth.account || "Unknown");
		auth.name = auth.name.charAt(0).toUpperCase()+auth.name.slice(1);

		if( (auth.account !== undefined) &&
			(auth.password !== undefined) &&
			(auth.password !== "")
		) {
			try {
				const pwdcred = new PasswordCredential({
					id: auth.account,
					password: auth.password,
					name: `${auth.name}@${ep}`,
					iconURL: this.db[ep].icon
				});
				if( pwdcred.iconURL.toLowerCase().startsWith("https:") == false ) {
					// gggrrr it has to be secure.
					delete pwdcred.iconURL;
				}
				navigator.credentials.store(pwdcred)
				.then(() => {
					// console.log("Authmgr: update- stored.")
				})
				.catch((error)=> { 
					console.log(error); 
				});
			} catch (error) {
				console.log(error)
			}
		}

		if(newacct == true) {
			let pretty = (auth?.name || auth.account);
			this.lociterm.menuhandler.update_oob_message(
				`🪪 '${pretty}' added to Login Manager.`
			);
		}

		this.save();
		return;
	}


	newEp(ep) {
		// console.log(`Authmgr new endpoint ${ep}`);
		let newep = new Object;
		newep.enabled = true;
		newep.creds = new Array;
		this.db[ep] = newep;
	}

	getEp(ep) {
		return(this.db[ep]);
	}

	setEpProperty(ep,property,val) {
		this.db[ep][property] = val;
	}

	getEpProperty(ep,property) {
		if(this.db[ep]) {
			return(this.db[ep][property]);
		} 
		return(undefined);
	}

	deleteAuth(ep,idx) {
		let creds = this.db[ep].creds;
		creds.splice(idx,1);
		this.save();
	}

	getConnectedEndpoint() {
		return(this.lociterm.reconnect_key?.endpoint);
	}

	// saves out the in-memory auth database, with sensitive fields removed.
	save() {
		let sanitized = ObjDeep.removeEmptyElements(this.db);
		for ( const [k,v] of Object.entries(sanitized) ) {
			for (let i =0; i<sanitized[k].creds.length; i++) {
				// delete sanitized[k].creds[i].password;
				// delete sanitized[k].creds[i].token;
			}
		}

		this.Storage.setItem(
			this.dbname,
			JSON.stringify(sanitized)
		)
	}

	load() {
		this.db = new Object;
		try {
			let db = JSON.parse(
				this.Storage.getItem(this.dbname)
			);
			if(db !== null) {
				this.db = db
			}
		} catch {
			return(false);
		};
		return(true);
	}

	// return the list of endpoints sorted on last use
	getEndpointList() {
		let keys = Object.keys(this.db);

		let uns = [];
		keys.forEach((k) => {
			uns.push( { 
				ep: k,
				last: (this.db[k].last || 0) 
			} );
		});
		uns.sort((a,b)=>(b.last - a.last));
		return(uns.map((e)=>(e.ep)));
	}


	// return a list of auth accounts for the given endpoint.
	getIdList(ep) {
		let creds = this.db[ep]?.creds;
		if(creds === undefined) {
			return(undefined);
		}
		return(creds.map((x)=>x));
	}

	// register the authmgr window.
	create_authbox(winid="sys_loginbox") {

		let l;

		let handle = this.mh.create_generic_live_window(
			winid,
			"Login Manager",
			// on open
			()=> this.create_authbox(winid), // required fn pointer back to this function.
			// on close
			""
		);
		if(handle.wait) {
			return(handle.overlay);
		}

		this.authbox = undefined;

		this.update_authbox(winid,handle.content);
		return(handle.overlay);
	}

	// update the authmgr window.
	update_authbox(winid="sys_loginbox",content) {

		let l;
		let win;
		let endpoint;
		let epicon;
		let id;
		let id_idx;
		let deets;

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


		if(this.authbox === undefined) {
			this.authbox = new Object;
			// get the endpoint from the current lociterm reconnect key
			let key_ep = this.lociterm.reconnect_key?.endpoint;
			let key_icon = this.lociterm.reconnect_key?.icon;
			endpoint = key_ep;
			epicon = key_icon;
			this.authbox.endpoint = endpoint;
			this.authbox.icon = key_icon;
		} else {
			endpoint = this.authbox?.endpoint;
		}

		// put an image of the endpoint at the top.
		let fig = document.createElement('figure');
		win.appendChild(fig);

		l = document.createElement('img');
		l.classList.add('siteicon');
		let iconimg = this.getEpProperty(endpoint,"icon");
		l.src = iconimg || TerminalIcon;
		l.onerror = ((e)=>{ e.currentTarget.onerror=null; e.currentTarget.src = TerminalIcon; });
		fig.appendChild(l);
		// endpoint image


		// make the list of all enpoints;
		let endpoints = this.getEndpointList();
		if(endpoints.includes(endpoint) == false) {
			endpoints.unshift(endpoint);
		}

		// where is endpoint in the set of endpoints?
		let endpoint_idx = endpoints.indexOf(endpoint);
		if(endpoint_idx == -1) {
			endpoint_idx = 0;
		}

		// Make the visible list of selections
		let endpoint_labels = endpoints.map((v,i,a)=>{return({name: v, label: v})});

		l = this.mh.create_generic_selector(
			`${winid}_ep_select`,
			`Server Endpoint`,
			endpoint_labels,
			endpoint_idx,
			((e)=>{
				let i = parseInt(e.srcElement.value);
				this.resetUItoEndpoint(endpoint);
				this.authbox.endpoint = endpoints[i];
				this.update_authbox(winid,content);
			})
		);
		win.appendChild(l);

		let enabledstate = true;
		if (this.getEp(endpoint)?.enabled !== undefined) {
			enabledstate = this.getEp(endpoint)?.enabled;
		}
		l = this.mh.create_generic_checkbox("${winid}_enable","Allow Auto-Login",
			enabledstate,
			((e) => {
				this.setEpProperty(endpoint,"enabled",e.srcElement.checked);
				this.save();
				this.update_authbox(winid,content);
			})
		);
		win.appendChild(l);

		// make the list of ids for the currently selected endpoint
		let ids = this.getIdList(endpoint);
		if((ids === undefined) || (ids.length == 0)) {
			// There were no ids for the endpoint
			ids = [];
		}

		// Make the visible list of selections
		let id_labels = ids.map((v,i,a)=>{
			if(v?.account == undefined) {
				// shouldn't happen.
				return({name: undefined, label: "Undefined"});
			}
			let charname = v.account.split(":")[1];
			let pretty = (v?.name || charname || v.account || "Unknown");
			return({name: v, label: pretty});
		});

		id_labels.unshift( { name: `new`, label: `(New Identity)` } );
		ids.unshift("");
		
		if(this.authbox?.account === undefined) {
			if(ids.length > 1) {
				id_idx = 1;
				id = ids[1];
			} else {
				id_idx = 0;
				id = ids[0];
				this.authbox.editpassword = true;
			}
			this.authbox.id_idx = id_idx;
			this.authbox.account = id;
		} else {
			id_idx = this.authbox.id_idx;
			id = this.authbox.account;
		}
	
		let auth = undefined;
		if(id_idx != 0) {
			auth = this.#getAuth(endpoint);
		} else {
			auth = new Object;
		}

		l = this.mh.create_generic_selector(
			`${winid}_id_select`,
			`Login As`,
			id_labels,
			id_idx,
			((e)=>{
				// what to change when selected.
				let i = parseInt(e.srcElement.value);
				this.authbox.id_idx = i;
				this.authbox.account = ids[i];
				if(i == 0) {  // damn that's annoying.
					this.authbox.editpassword = true;
				} else {
					this.authbox.editpassword = false;
				}
				if(i > 1) {
					// Move the item to the default position
					const [cred] = this.db[endpoint].creds.splice(i-1,1);
					this.db[endpoint].creds.unshift(cred);
					// start over
					this.resetUItoEndpoint(endpoint);
				}
				this.update_authbox(winid,content);

			})
		);
		win.appendChild(l);

		deets = this.mh.create_generic_details("Actions",`${winid}_deets`);
		win.appendChild(deets);
		// if you want to change something on the deets toggle....
		//deets.addEventListener('toggle',(e)=>{});

		if( (auth?.account !== undefined) && 
			(this.authbox?.editpassword !== true)
		) {
			let action = "Change Password";
			if(auth?.password === undefined) {
				action = "Add Password";
			}
				
			l = this.mh.create_generic_button(
				`${winid}_pwchange`,
				action,
				"button",
				((e)=>{
					this.authbox.editpassword = true;
					this.update_authbox(winid,content);
				})
			);
			deets.appendChild(l);
		}

		// Show the username/password editor 
		if(this.authbox?.editpassword === true) {

			deets.open = true;

			// for browser auto-fill and credential manager reasons, username
			// and password should appear inside a form.
			l = document.createElement('form');
			deets.appendChild(l);
			l.setAttribute("actions","");
			l.setAttribute("method","dialog");
			
			let frm = l;

			// Username - only open it for brand new ids.
			l = this.mh.create_generic_input(
				`${id}_username`,"Account","text","Enter Account",
				(e)=>{ 
					this.authbox.newaccount = e.srcElement.value.trim();
					e.srcElement.value = this.authbox.newaccount;
					return;
				}
			);
			l.childNodes[1].setAttribute("autocapitalize","none");
			l.childNodes[1].setAttribute("autocomplete","username");
			if(this.authbox.badaccount == true) {
				this.authbox.badaccount = false;
				l.childNodes[0].style.color = "var(--ui-accent-color)";
				l.childNodes[1].placeholder = "Enter a New Account";
			}
			if(auth?.account == undefined) {
				l.childNodes[1].value = "";
				l.style.visibility = undefined;
				l.style.display = undefined;
			} else {
				l.childNodes[1].value = auth.account;
				l.style.visibility = 'hidden';
				l.style.display = 'none';
			}
			frm.appendChild(l);

			// Password
			l = this.mh.create_generic_input(
				`${id}_password`,"Password","password","Enter Password",
				(e)=>{ 
					this.authbox.newpassword = e.srcElement.value; 
					return;
				}
			);
			l.childNodes[1].setAttribute("autocapitalize","none");
			l.childNodes[1].setAttribute("autocomplete","new-password");
			l.childNodes[1].value = auth?.password || "";
			frm.appendChild(l);

			// add a checkbox.
			l = this.mh.create_generic_checkbox("pwshow","Show Password",
				false,
				((e) => {
					let pw = document.getElementById(`${id}_password`);
					if(pw?.type === "password") {
						pw.type = "text";
					} else {
						pw.type = "password";
					}
				})
			);
			frm.appendChild(l);
	
			if(auth?.account == undefined) {
				l = this.mh.create_generic_button(
					`${winid}_pwsubmit`,
					"Create",
					"submit",
					((e)=>{
						// newaccount must not be "" and must not already exist.
						let ok = true;
						if( (this.authbox.newaccount === undefined) ||
							(this.authbox.newaccount == "")
						) {
							ok = false;
						}
						if(this.db[endpoint]?.creds !== undefined) {
							this.db[endpoint].creds.forEach((e)=>{
								if(e.account == this.authbox.newaccount) {
									ok = false;
								}
							});
						}
						if(ok === false) {
							// it was a dup or didn't exist.
							this.authbox.badaccount = true;
							this.update_authbox(winid,content);
						} else {
							let auth = new Object;
							auth.account = this.authbox.newaccount;
							auth.password = this.authbox.newpassword;
							this.#newAuth(endpoint,auth);
							this.resetUItoEndpoint(endpoint);
							this.update_authbox(winid,content);
						}
					})
				);
				deets.appendChild(l);
			} else {
				l = this.mh.create_generic_button(
					`${winid}_pwsubmit`,
					"Apply",
					"submit",
					((e)=>{
						let auth = this.#getAuth(endpoint,id);
						auth.password = this.authbox.newpassword;
						this.#updateAuth(endpoint,auth);
						this.resetUItoEndpoint(endpoint);
						this.update_authbox(winid,content);
					})
				);
				deets.appendChild(l);

			}
		}


		// Show the delete auth-token button
		if(auth?.token !== undefined) {
			l = this.mh.create_generic_button(
				`${winid}_forget_token`,
				"Forget Auth Token",
				"button",
				((e)=>{
					let auth = this.#getAuth(endpoint,id);
					delete auth.token;
					this.#updateAuth(endpoint,auth);
					this.update_authbox(winid,content);
				})
			);
			deets.appendChild(l);
		} else {
			// show the delete account button.
			if( (auth?.account !== undefined) &&
				(auth.account !== '')
			) {
				l = this.mh.create_generic_button(
					`${winid}_delete`,
					"Delete Login",
					"button",
					((e)=>{
						this.deleteAuth(endpoint,id);
						this.resetUItoEndpoint(endpoint);
						this.update_authbox(winid,content);
					})
				);
				deets.appendChild(l);
			}
		}

		// Show all the fields.
		if(this.debug == true) {

			deets = this.mh.create_generic_details("Debuggery",`${winid}_deets`);
			deets.childNodes[0].style.color = "var(--ui-accent-color)";
			win.appendChild(deets);

			let extras = ["name","id","username","account","password","provider","token","last"];

			extras.forEach((item)=>{
				if(auth[item] !== undefined) {
					l = this.mh.create_generic_input(
						`${winid}_debug_${item}`,item,"text",item,
						(e)=>{ 
							auth[item] = e.srcElement.value; 
							this.save();
							return;
						}
					);
					l.childNodes[0].style.color = "var(--ui-accent-color)";
					l.childNodes[1].value = auth[item] || "";
					deets.appendChild(l);
				}
			});

		}


		if( (auth?.account !== undefined) &&
			(auth.account !== '') 
		) {
			let l = document.createElement('br');
			win.appendChild(l);
			l = this.mh.create_generic_button(
				`${winid}_connect_now`,
				"Connect",
				"button",
				((e)=>{
					this.mh.close(winid);
					this.resetUItoEndpoint(endpoint);
					this.lociterm.reconnect_key = "";
					this.lociterm.endpointConnect(endpoint);
				})
			);
			win.appendChild(l);
		}


		return(content);
	}

	// this.authbox holds a bunch of current ui state.  This command deletes
	// all of it except the endpoint itself.  Its a UI restart.
	resetUItoEndpoint(ep) {
		delete this.authbox;
		this.authbox = { endpoint: ep };
	}

}

export { AuthMgr };
