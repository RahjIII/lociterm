// objdeep.js - deep merge and intersect for jobjs.
// Created: 
// $Id: objdeep.js,v 1.1 2024/04/30 16:53:36 malakai Exp $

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


function isObject(item) {
  return (item && typeof item === 'object' && !Array.isArray(item));
}

function isNullish(item) {
	return(item === null || item === undefined);
}

function isEmptyString(item) {
	return(item === '');
}

function isEmptyArray(item) {
	return(Array.isArray(item) && item.length === 0);
}

function isEmptyObj(item) {
	return(
		item !== null && 
		typeof item === 'object' && 
		!Array.isArray(item) && 
		Object.keys(item).length === 0
	);
}

// This function stolen from stack overflow, without attribution. :( sorry.
export function merge(target, source) {
	const isObject = (item) => { 
		return (item && typeof item === 'object' && !Array.isArray(item));
	};
  let output = Object.assign({}, target);
  if (isObject(target) && isObject(source)) {
    Object.keys(source).forEach(key => {
      if (isObject(source[key])) {
        if (!(key in target))
          Object.assign(output, { [key]: source[key] });
        else
          output[key] = merge(target[key], source[key]);
      } else {
        Object.assign(output, { [key]: source[key] });
      }
    });
  }
  return output;
}


// This code was modified from above code.  -jsj
// remove source keys from target.
export function strip(target, source) {
	const isObject = (item) => { 
		return (item && typeof item === 'object' && !Array.isArray(item));
	};
	let output = Object.assign({}, target);
	if (isObject(target) && isObject(source)) {
		Object.keys(source).forEach(key => {
			if (isObject(source[key])) {
				output[key] = strip(target[key], source[key]);
				if(Object.keys(output[key]) == 0) {
					delete output[key];
				}
			} else {
				delete output[key];
			}
		});
	}
	return output;
}

// A recursively deep forEach for standard objects.
export function forEachDeep (obj, fn, path=[]) {
	
	if(obj === undefined) return;
	if(obj === null) return;
	if(typeof obj !== 'object') return;
	if(Array.isArray(obj)) return;

	Object.keys(obj).forEach( (key)=> {
		const thislevel = [...path, key];
		const val = obj[key];
		// The callback function prototype is:
		// fn(key,val,pathofkey);
		// Note that it will be called at each level, not just for leaves.  The
		// function should filter out typeof object if it only wants to act on
		// the leaf values.
		fn(key,val,thislevel.join('.'));

		if(val !== null && typeof val === 'object') {
			// iterate into the next object
			forEachDeep(val,fn,thislevel)
		}
	});
}

// for (A intersect B), C = A.  (key and value from A goes to C, iff key is
// also in B.)
export function intersect(a, b) {
	const c = {};

	for(const key in a) {
		let inb = Object.hasOwn(b,key);
		if (inb) {
			if(isObject(a[key]) && isObject(b[key])) {
				c[key] = intersect(a[key],b[key]);
			} else {
				c[key] = structuredClone(a[key]);
			}
		} 
	}
	return(c);
}

// returns the value associated with the path in the object
export function findobj(path,obj) {
	return path.split('.').reduce(
		(p, c) => { return p ? p[c] : null },
		obj
	)
}

// sets the value associated with the path in the object, creating parents as
// required.
export function setobj(path,obj,val) {
	let keys = path.split(".");
	let lastkey = keys.pop();
	let spot = keys.reduce(
		(o,p)=> {
			if( o[p] === undefined ) {
				if((typeof val == 'object') && Array.isArray(val)) {
					o[p] == new Array;
				} else {
					o[p] = new Object;
				}
			}
			return(o[p]);
		},
		obj
	);
	spot[lastkey] = val;
	return(val);
}

// deletes the item associated with the path from the object.
export function delobj(path,obj) {
	const keys = path.split('.');
	const lastkey = keys.pop();
	const spot = keys.reduce(
		(c,k) => { return(c && c[k] !== undefined ? c[k] :undefined); },
		obj
	)
	if(spot && typeof spot === 'object') {
		return delete spot[lastkey];
	} 
	return(false);
}


// Creates a map based on a deep traversal of all the paths in the obj, and
// their values.
export function newMapFromLeaves(obj) {
	const m = new Map();
	forEachDeep(obj,(k,v,p)=>{ 
		if( !isObject(v) ) {
			m.set(p,structuredClone(v));
		}
	});

	return(m);
}

// returns a clone of a, with any key/values that exactly match a set in b
// removed.  (returns the values in a that are changed from b)
export function delta(a, b) {

	const c = structuredClone(a);
	const am = newMapFromLeaves(a);
	const bm = newMapFromLeaves(b);
	
	am.forEach((value,key,map)=> {
		if(bm.has(key) && (bm.get(key) == value)) {
			delobj(key,c);
		}
		// for arrays, use a stringify check.
		if(bm.has(key) && (typeof value === 'object') && Array.isArray(value)) {
			if(JSON.stringify(value) == JSON.stringify(bm.get(key))) {
				delobj(key,c);
			}
		}
	});
	return(removeEmptyElements(c));
}

// sanitize a structure. based on multiple stack-overflow solutions.
export function removeEmptyElements(obj) {

	if(obj == null || typeof obj !== 'object') {
		return(obj);
	}

	// arrays.
	if(Array.isArray(obj)) {
		return ( 
			obj
			.map((i)=>removeEmptyElements(i))
			.filter((i)=>{
				if(isNullish(i) || isEmptyString(i)) return(false);
				if(isEmptyObj(i)) return(false);
				return(true);
			})
		);
	}

	// objects
	return Object.keys(obj).reduce((acc,key) => {
		const val = removeEmptyElements(obj[key]);

		if( isNullish(val) || 
			isEmptyString(val) || 
			isEmptyArray(val) || 
			isEmptyObj(val)
		) {
			return acc;
		}
		acc[key] = val;
		return acc;
	},{});
}
