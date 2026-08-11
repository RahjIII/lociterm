// char_login.js - A GMCP Char.Login module for Lociterm
// Created: Wed Apr  3 05:34:00 PM EDT 2024
// $Id: char_login.js,v 1.1 2024/12/06 04:59:51 malakai Exp $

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

import TerminalIcon from '../img/bezeltermicon192.png';

class CharLogin {


	constructor(gmcp) {
		// Get us a path back to the parent
		this.gmcp = gmcp;

		this.codeName = "CharLogin"; 
		this.moduleName = "Char.Login"; 
		this.moduleVersion  = "2";

		this.charLoginTypes = { type: [] };
		this.charLoginRequested = undefined; // set to a supported type when chosen
		this.serverVersion = 1;

		this.holdAutologin = 0;

		this.authenticated = false;
		this.auth = undefined;
		this.authvia = undefined;
		this.oauthparams = undefined; // set url nonce and provider when recieved.

		this.pwdata = {};
	
		// Init the module callbacks.  Note that these are the GMCP "server →
		// client" messages.  The m variable is the JSON object corresponding
		// to the GMCP message.  
		this.gmcp.addCommand("char.login.default",(m) => this.charLoginDefault(m));
		this.gmcp.addCommand("char.login.url",(m) => this.charLoginUrl(m));
		this.gmcp.addCommand("char.login.token",(m) => this.charLoginToken(m));
		this.gmcp.addCommand("char.login.result",(m) => this.charLoginResult(m));

	}

	init() {
		this.authenticated = false;
		this.auth = undefined;

		if(document.getElementById("sys_askurlauth") == null) {
			this.gmcp.lociterm.menuhandler.mydiv.appendChild(
				this.create_askUrlAuth("sys_askurlauth")
			); 
		}

		if(document.getElementById("sys_askpwauth") == null) {
			this.gmcp.lociterm.menuhandler.mydiv.appendChild(
				this.create_askPwAuth("sys_askpwauth")
			); 
		}
	}

	goodbye() { 
		this.authenticated = false;
		this.auth = undefined;
	}

	// Functions called by gmcp.addCommand handler should go here.

	// this indicates a start of authentication request. It sets the this.auth
	// parameters.
	charLoginDefault(message) {

		let lociterm = this.gmcp.lociterm;
		this.charLoginTypes = message;


		// Char.Login 2 has a version string that we can check, Char.Login 1
		// does not.
		if( this.charLoginTypes.version !== undefined ) {
			this.serverVersion = this.charLoginTypes.version;
		}
		console.log(`GMCP Login version ${this.serverVersion} requested.`);

		if(this.holdAutologin > 0) {
			this.holdAutologin--;
			console.log(`GMCP Auto Login is temporarily disabled..`);
			this.charLoginCancel({});
			return;
		}

		// check if the type is supported.
		if( (this.charLoginTypes.type == undefined) ) {
			// ooops we don't support that type.
			console.log("GMCP Login, server didn't send any login types.");
			this.charLoginCancel({});
			return;
		}

		// Get our authentication record for this endpoint
		this.auth = this.gmcp.lociterm.authmgr.getAuth();

		const logintype = this.charLoginTypes.type;

		if( this.auth.disabled === true ) {
			console.log("Authmgr says automatic login is disabled.");
			this.charLoginCancel();
			return;
		}

		// If there's a token available, that's the one to use.
		if ((this.auth?.token !== undefined) &&
			(this.auth?.account !== undefined) 
		) {
			console.log(`Authmgr returned a token for account ${this.auth.account}`);
			this.gmcp.send("Char.Login.Reconnect", { 
				account: this.auth.account,
				token: this.auth.token
			});
			return;
		}

		for (const proto of logintype) {
			this.authvia = proto;
			if( proto == 'password-credentials' ) {
				// do password-credentials login
				// 
				// Could open the window and prompt for a username,  but then
				// newbies would always experience a login window they couldn't
				// use, and oldbies who don't want to use the client login
				// feature would always have to dismiss it.  I think it plays
				// better leaveing gmcp login as a feature that returning
				// players enable.
				//
				// Full auto-login
				if( (this.auth.username !== undefined) &&
					(this.auth.password !== undefined) &&
					(this.auth.password !== "")
				) {
					this.gmcp.send("Char.Login.Credentials", { 
						account: this.auth.username,
						password: this.auth.password,
						version: this.moduleVersion
					});
					return;
				} 

				// There's a username, but no password.  Deal with that.
				if( (this.auth.username !== undefined) ) {

					this.pwdata.username = this.auth.username;	
					this.gmcp.lociterm.menuhandler.open("sys_askpwauth");
					return;
				}

				// nope, not ready.
				console.log(`GMCP Login ${proto} not ready.`);

			} else if( proto == 'oauth' ) {
				// do oauth login (if there had been a token, it would have
				// already been sent.)

				// Full auto-login
				if( (this.auth.account !== undefined) &&
					(this.auth.provider !== undefined)
				) {
					this.gmcp.send("Char.Login.Credentials", { 
						account: this.auth.account,
						provider: this.auth.provider,
						version: this.moduleVersion
					});
					return;
				}

				// nope, not ready.
				console.log(`GMCP Login ${proto} not ready.`);

			} else {
				// ooops we don't support that type.
				console.log(`GMCP Login ${proto} not supported.`);
			}
			this.authvia = undefined;
		}

		// There was no supported method we could use, and silence is NOT
		// golden.  We have to inform the server that we don't have the right
		// stuff right now, and it should take over for inband auth.
		console.log(`GMCP No login protocols were ready for use.`);
		this.charLoginCancel();
		return;
	}

	// This result message indicates the success or failure of the
	// authentication attempt.
	charLoginResult(message) {
		
		if(this.auth === undefined) {
			// We no longer have (or never had) auth creds for this session.
			console.error(`Char.Login.Result message recieved out of sequence?`);
			return;
		}

		let lociterm = this.gmcp.lociterm;

		if( (message.success != undefined) &&
			((message.success == false) || 
				(message.success == 'false') // GMCP===ARRGH.
			)
		) {
			this.authenticated = false;

			// Let authmgr know that its credentials didn't work.  It may want
			// to revoke a token, or try to take some other kind of action to
			// break a login failure cycle.
			this.gmcp.lociterm.authmgr.authRejected(this.auth);
		
			console.log(`GMCP Login Failed: ` + message.message);
			lociterm.menuhandler.update_oob_message(
				`⛔ ${message.message}`
			);
		} else {
			this.authenticated = true;
		}
		// Do not let go of the auth credentials.  A token message is allowed
		// to come any time after the result for key rotation and invalidation
		// purposes.
		// this.auth == undefined;  NO!
		let now = new Date();
		this.auth.last = now.toISOString();
		this.gmcp.lociterm.authmgr.updateAuth(this.auth);
	}
	

	// Put functions to be called directly by other parts of lociterm here.

	// client cancels the login attempt. 
	charLoginCancel() {
		this.authenticated = false;
		console.log("GMCP Login canceled.");
		this.gmcp.send("Char.Login.Credentials",{});
	}

	// parse the server Char.Login.URL message
	charLoginUrl(message) {

		let lociterm = this.gmcp.lociterm;
		
		if( message.url === undefined ) {
			console.log(`GMCP Char.Login.URL recieved without an url? canceled.`);
			this.charLoginCancel();
			return;
		}

		// enforce some sanity on that url.
		let importurl = undefined;
		try { 
			importurl = new URL(message.url);
			if( (importurl.protocol !== 'https:') &&
				(importurl.protocol !== 'http:')
			) {
				throw new Error(`invalid url method.`);
			}
		} catch (error) { 
			console.log(`GMCP Char.Login.URL ${error}.`);
			this.charLoginCancel();
			return;
		}

		this.oauthparams = new Object;
		this.oauthparams.url = message?.url;
		this.oauthparams.nonce = message?.nonce;
		this.oauthparams.provider = message?.provider;

		// GMCP Char.Login.URL open the requestor.

		// FIXME this timeout is a hack because the window gets withdrawn by
		// other oob messages during login!
		setTimeout( ()=> {
			lociterm.menuhandler.open("sys_askurlauth");
		},300);

		return;
	}

	// Opens the URL authorization menu.  Because of browser security
	// constraints, opening an external page has to be done via a direct user
	// action like a clickhandler.  The browser won't let us automatically open
	// the page from within a socket handler.
	create_askUrlAuth(menuname="sys_askurlauth") {

		let lociterm = this.gmcp.lociterm;
		let mh = this.gmcp.lociterm.menuhandler;
		let cg = this.gmcp.lociterm.connectgame;
		
		let handle = mh.create_generic_live_window(
			menuname,
			"External Authentication",
			()=>this.create_askUrlAuth(menuname), // required fn pointer back to this function.
		);

		if(handle.wait) {
			return(handle.overlay);
		}

		let win = handle.content;
		win.classList.add("askurlauth");

		// clear out whatever was there.
		while(win.children[0] != undefined) {
			win.children[0].remove();
		}

		let l = document.createElement('p');
		l.innerText = `Do you want to open a web page on an external site for authentication?`
		win.appendChild(l);

		l = cg.connect_link("Authentication Provider",this.oauthparams.url,this.oauthparams.provider);
		win.appendChild(l);

		win.appendChild(l);
		let ul = document.createElement('ul');
		win.appendChild(ul);

		l = mh.create_generic_button(
			`${this.menuname}_allow`,
			'Open', 
			'submit',
			((e)=>{
				window.open(this.oauthparams.url);
				mh.done();
			})
		);
		win.appendChild(l);

		l = mh.create_generic_button(
			`${this.menuname}_Deny`,
			'Deny', 
			'submit',
			((e)=>{ 
				this.charLoginCancel();
				mh.done();
			})
		);
		win.appendChild(l);
	}

	// handle the Char.Login.Token message
	charLoginToken(message) {

		if(this.auth === undefined) {
			// We no longer have (or never had) auth creds for this session.
			console.error(`Char.Login.Token message recieved out of sequence?`);
			return;
		}

		if ((message.account === undefined) ||
			(message.token === undefined)
		) {
			console.error(`Char.Login.Token malformed token message, needs account and token. ${JSON.stringify(message)}`);
			return;
		}

		if( (this.auth.account !== undefined) &&
			(this.auth.account !== message.account) 
		) {
			console.error(`Char.Login.Token a token for an account that doesn't match current auth?`);
		}

		this.auth.account = message.account;
		this.auth.token = message.token;
		if(this.oauthparams?.provider !== undefined) {
			this.auth.provider = this.oauthparams?.provider;
		}
		this.gmcp.lociterm.authmgr.updateAuth(this.auth);

	}

	sendPasswordCredentials(auth) {
		this.gmcp.send("Char.Login.Credentials", { 
			account: auth.username,
			password: auth.password,
			version: this.moduleVersion
		});
	}

	sendOauth(auth) {
		this.gmcp.send("Char.Login.Credentials", { 
			account: auth.account,
			password: auth.provider,
			version: this.moduleVersion
		});
	}

	// register the authmgr window.
	create_askPwAuth(winid="sys_askpwauth") {

		let l;
		let mh = this.gmcp.lociterm.menuhandler;

		let handle = mh.create_generic_live_window(
			winid,
			"Char Login",
			// on open
			()=> this.create_askPwAuth(winid), // required fn pointer back to this function.
			// on close
			""
		);
		if(handle.wait) {
			return(handle.overlay);
		}

		this.authbox = undefined;

		this.update_askPwAuth(winid,handle.content);
		return(handle.overlay);
	}

	// update the authmgr window.
	update_askPwAuth(winid="sys_askpwauth",content) {

		let l;
		let win;
		const endpoint = this.gmcp.lociterm.reconnect_key?.endpoint;
		const icon = this.gmcp.lociterm.reconnect_key?.icon;
		let epicon;
		let id;
		let id_idx;
		let deets;

		let lociterm = this.gmcp.lociterm;
		let mh = this.gmcp.lociterm.menuhandler;
		let cg = this.gmcp.lociterm.connectgame;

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

		// put an image of the endpoint at the top.
		let fig = document.createElement('figure');
		win.appendChild(fig);

		l = document.createElement('img');
		l.classList.add('siteicon');
		l.src = icon || TerminalIcon;
		l.onerror = ((e)=>{ e.currentTarget.onerror=null; e.currentTarget.src = TerminalIcon; });
		fig.appendChild(l);

		// endpoint image
		l = document.createElement('figcaption');
		l.classList.add('gamehost');
		l.id=`${id}_gamehost`;
		l.innerText = endpoint || "(No Server)";
		fig.appendChild(l);

		// username and password should appear inside a form.
		l = document.createElement('form');
		win.appendChild(l);
		l.setAttribute("actions","");
		l.setAttribute("method","dialog");
		
		let frm = l;

		// Username
		l = mh.create_generic_input(
			`${id}_username`,"Username","text","Enter Username",
			(e)=>{ 
				this.pwdata.username = e.srcElement.value.trim();
				e.srcElement.value = this.pwdata.username;
				return;
			}
		);
		l.childNodes[1].setAttribute("autocapitalize","none");
		l.childNodes[1].setAttribute("autocomplete","username");
		l.childNodes[1].value = this.pwdata?.username || "";
		frm.appendChild(l);

		// Password
		l = mh.create_generic_input(
			`${id}_password`,"Password","password","Enter Password",
			(e)=>{ 
				this.pwdata.password = e.srcElement.value; 
				return;
			}
		);
		l.childNodes[1].setAttribute("autocapitalize","none");
		l.childNodes[1].setAttribute("autocomplete","password");
		l.childNodes[1].value = "";
		frm.appendChild(l);

		// add a checkbox.
		l = mh.create_generic_checkbox("pwshow","Show Password",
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
	
		l = mh.create_generic_button(
			`${winid}_pwsubmit`,
			"Login",
			"submit",
			((e)=>{
				if( (this.pwdata?.username !== undefined) &&
					(this.pwdata?.username !== "") &&
					(this.pwdata?.password !== undefined)
				) {
					this.gmcp.send("Char.Login.Credentials", { 
						account: this.pwdata.username,
						password: this.pwdata.password,
						version: this.moduleVersion
					});
				}
				this.pwdata = {};
				mh.done();
			})
		);
		frm.appendChild(l);

		l = mh.create_generic_button(
			`${winid}_pwcancel`,
			"Cancel",
			"submit",
			((e)=>{
				this.charLoginCancel();
				this.pwdata = {};
				mh.done();
			})
		);
		frm.appendChild(l);
	}

}

export { CharLogin };
