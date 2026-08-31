External Package Format
-----------------------

The external package format is a JSON format file with the same structure as 

`../client/src/default_prefs.json`

See the file

`../client/src/defined_prefs.json`

For a textual description of the options.

The options given in a package override the default values, and options not
defined in a package are left alone.  However, most options have reasonable
and/or dynamicly caclulated default values, so you don't have to define
everything exhastively.

Note that NOT all of the defined options can be used freely within a loadable
package!  Lociterm will always ask the user for permission before applying
preferences found in the 

`../client/src/protected_prefs.json`

file.  This is generally done to prevent a package from being able to override
accessibility settings required by the user.  However, the preferences listed
in 

`../client/src/prohibited_prefs.json`

are NEVER set by an external package load, and are always filtered out.  This
is to prevent an external package from 'taking over' things like the launcher
menu.
