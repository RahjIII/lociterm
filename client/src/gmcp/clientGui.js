// client.js - A Lociterm GMCP module for Client.GUI
// Created: Sat Jun 27 12:29:15 AM EDT 2026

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

class ClientGui {

	constructor(gmcp) {
		// Get us a path back to the parent
		this.gmcp = gmcp;

		this.codeName = "ClientGui";  // Required!
		this.moduleName = "Client.GUI";  // Required!
		this.moduleVersion  = "2";           // Required!

		this.suggestions = []; // empty to start.
	
		// Init the module callbacks.  The m variable is the JSON object
		// corresponding to the GMCP message.
		this.gmcp.addCommand("client.gui",(m)=>this.gui(m));
		// ... add as many as you need, and define them later in this file.

	}

	init() {  // Required!
		// will be called just *after* gmcp sends a Core.Supports message,
		// which MAY happen more than once.  (Consider additional calls to be a
		// re-init of the protocol.)
		this.suggested = []; // empty to start.
	}

	goodbye() { // Required!
		// will be called on reciept of core.goodbye. Can be used to clean up
		// any held state.
		this.suggested = [];
	}

	// Functions called by gmcp.addCommand handler should go here.

	// generate a empty.template.set message. Its a useful convention to name
	// functions that will send a GMCP message back to the server with a send
	// prefix.
	// sendGet() {
	//	this.gmcp.send("Empty.Template.Get",{});
	// }

	// handle a empty.template.set message.
	gui(message) {
		// Note the path back to the lociterm object is via our parent gmcp.
		let lociterm = this.gmcp.lociterm;
	
		// debugging.
		let show = `GMCP ${this.moduleName}: ${JSON.stringify(message)}`;
		console.log(show);

		if(Object.keys(message).length == 0) {
			// the message was empty, meaning its a list terminator.
			// not taking any special action for that, just return.
			return;
		}

		// save the message, whatever it is, as long as it isn't empty.
		this.suggested.push(message);

		// Client.GUI 1 messages don't specifiy the client.  
		if((message.client === undefined) &&
			(typeof message.url == 'string') 
		) {
			// We don't support mudlet packages.
			let msg = `GMCP ${this.moduleName}: unsupported Client.GUI type 1 message.`;
			console.log(msg);
			return;
		}

		if(message.client == this.gmcp.hello.client) {
			// fetch it with no further ado.  (should probably have an
			// enable/disable thing here).
			lociterm.pref.fetchExternalPkg(message.url);
		} else if(message.client !== undefined) {
			let msg = `GMCP ${this.moduleName}: unsupported client ${message.client}`;
			console.log(msg);
		} else {
			let msg = `GMCP ${this.moduleName}: unsupported package.`;
			console.log(msg);
		}

		return;
	}

	// Put functions to be called directly by other parts of lociterm here.
	// The index of the module is the class name of this module.  The calling
	// convention looks like:
	// 
	//    lociterm.gmcp.mod("EmptyTemplate").anExample("hey","you");
	// anExample(a,b) { // whatever args you want.
	//	console.log(`My two args were ${a} and ${b}`);
	//	return(42);  // whatever return you want.
	//}

	// Good Luck!  -jsj
}

export { ClientGui };
