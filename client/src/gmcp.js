// gmcp.js - generic mud communication protocol for lociterm
// Created: Wed Apr  3 05:34:00 PM EDT 2024
// $Id: gmcp.js,v 1.11 2024/12/06 04:59:51 malakai Exp $

// Copyright © 2024-2027 Jeff Jahr <malakai@jeffrika.com>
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
// This is a gmcp protocol handler class for lociterm.  It includes hooks for
// handling some of the Core functionality, and for loading up other modules
// out of the gmcp source directory.

import PackageData from '../package.json';
import { LociHotkey } from './gmcp/loci_hotkey.js';
import { LociClihelper } from './gmcp/loci_clihelper.js';
import { LociMenu } from './gmcp/loci_menu.js';
import { CharLogin } from './gmcp/char_login.js';
import { ClientMedia } from './gmcp/mcmp.js';
import { CharMod } from './gmcp/char_mod.js';

class GMCP {

	module = [];
	supportsSet = [];
	moduleCount = [];		// per module message counter.
	commandIn = new Map();	// A map of registered command handlers
	commandOut = new Map();	// A map of registered command handlers

	constructor(lociterm) {
		// Get us a path back to the parent terminal.
		this.lociterm = lociterm;
		this.enabled = false;
		this.hello = {
			"client": `${PackageData.name}`,
			"version": `${PackageData.version}`
		};

		// These are the GMCP commands that the client knows how to respond to.
		// the keys MUST be in lower case!
		this.addCommandIn("core.enable",(m) => this.coreEnable(m));
		this.addCommandIn("core.disable",(m) => this.coreDisable(m));
		this.addCommandIn("core.goodbye",(m) => this.coreGoodbye(m));
		this.addCommandOut("core.hello");
		this.addCommandOut("core.supports.set");

		this.initModule(new CharLogin(this));
		this.initModule(new LociHotkey(this));
		this.initModule(new LociMenu(this));
		this.initModule(new LociClihelper(this));
		this.initModule(new ClientMedia(this));
		this.initModule(new CharMod(this));
	
		// inline debug can contain a set of package prefixes, or is false
		//this.inlineDebug = ["Core","Char"]
		this.inlineDebug = false;
	}

	mod(name) {
		return(this.module[name])
	}

	initModule(mod) {
		this.supportsSet.push(`${mod.moduleName} ${mod.moduleVersion}`);
		let modname = mod.codeName;
		this.module[modname] = mod;
	}

	isEnabled() {
		return(this.enabled);
	}

	// depreciated command, use addCommandIn() instead.
	addCommand(command,fn) {
		this.addCommandIn(command,fn);
	}

	addCommandIn(command,fn=()=>{return(false)}) {
		// ensure the command gets added to the map in lower case.
		this.commandIn.set(command.toLowerCase(),fn);
	}

	addCommandOut(command,fn=()=>{return(true)}) {
		// ensure the command gets added to the map in lower case.
		this.commandOut.set(command.toLowerCase(),fn);
	}

	updateModuleStat(module) {

		let mod = module.toLowerCase();
		// Tweak the module counters.  Note this will intentionally count unhandled
		// module messages too, for debugging.
		if( this.moduleCount[mod] === undefined ) {
			this.moduleCount[mod] = 1;
		} else {
			this.moduleCount[mod]++;
		}
	}

	// parse out the module, and handle the message. 
	parse(module,message) {

		this.updateModuleStat(module);

		if(this.inlineDebug !== false) {
			this.inlineDebugPrint('IN',module,message);
		}

		var fn = this.commandIn.get(module.toLowerCase());
		if(fn == undefined) {
			// they'll show up in netstat, don't log to console anymore.
			// console.warn(`Unsupported module: ${module} msg ${message}`);
			return;
		}
		return( fn(message) );
	}

	isSupportedModule(module) {
		let fn = this.commandIn.get(module.toLowerCase());
		if(fn == undefined) {
			fn = this.commandOut.get(module.toLowerCase());
		}
		return( (fn==undefined)?0:1);
	}
	
	send(module,obj) {
		if(!this.isEnabled()) return;

		var fn = this.commandOut.get(module.toLowerCase());

		if(fn(obj)) {

			if(this.inlineDebug !== false) {
				this.inlineDebugPrint('OUT',module,obj);
			}

			this.updateModuleStat(module);

			this.lociterm.doSendGMCP(module,obj);
		}
	}

	sendSupports() {
		if(this.enabled === false) return;

		console.log(`Core.Supports.Set ${this.supportsSet}`);
		this.send("Core.Supports.Set",this.supportsSet);

		for (const [key, module] of Object.entries(this.module)) {
			if( module.init !== undefined ) {
				module.init();
			}
		}
	}

	coreEnable(message) {
		console.log("GMCP Enabled.");
		this.moduleCount = [];
		this.enabled = true;
		// send client hello
		//let obj = new Object();
		//obj.client = `${PackageData.name}`
		//obj.version = `${PackageData.version}`
		this.send("Core.Hello",this.hello);
		// send the supports list.
		this.sendSupports();
	}

	coreGoodbye(message) {
		for (const [key, module] of Object.entries(this.module)) {
			if( module.goodbye !== undefined ) {
				module.goodbye(message);
			}
		}
		this.charLoginRequested = undefined;
		this.lociterm.menuhandler.update_oob_message(
			`💻 ${message}`
		);
	}

	coreDisable(message) {
		console.log("GMCP Disabled.");
		this.moduleCount = [];
		this.enabled = false;
	}

	inlineDebugPrint(direction,module,message) {
		if(this.inlineDebug === false) return;

		if ((this.inlineDebug == true) ||
			(this.inlineDebug == "all") ||
			(this.inlineDebug == "true")
		) {
			this.lociterm.terminal.write(`GMCP ${direction}: ${module} `);
			this.lociterm.terminal.writeln(`${JSON.stringify(message,null,4)}`);
			return;
		}
		
		for( const prefix of this.inlineDebug ) {
			if( module.toLowerCase().startsWith(prefix.toLowerCase()) ) {
				this.lociterm.terminal.write(`GMCP ${direction}: ${module} `);
				this.lociterm.terminal.writeln(`${JSON.stringify(message,null,4)}`);
			}
		}
		return;
	}

}

export { GMCP };
