External Package Format
-----------------------

# Loading an External Package

LociTerm can load an external set of preferences and menu definitions ("a
package") from an external website, to provide a custom look and feel for a
game.  Package URLs must be https:// and the remote web server must be
configured for CORS (Cross-Origin Resource Sharing). 

A package can be specified by the player in two ways.  The first is through the
"package manager" interface located under "User Interface" -> "Themes".  The
user supplies the URL for the package.  The second is as an argument on the URL
line for a game, using the `pkg=` directive.  For example: 

`https://localhost:5001/?host=mygame.com&port=4000&pkg=https://mygame.com/pkg/testpkg.json`


# File Format

The external package format is a JSON format file with the same structure as 

`../client/src/default_prefs.json`

See the file

`../client/src/defined_prefs.json`

For a textual description of the options.

The options given in a package override the default values, and options not
defined in a package are left alone.  Most options have reasonable and/or
dynamically calculated default values, so you don't have to define everything
exhaustively.

Note that NOT all of the defined options can be used freely within a loadable
package!  Lociterm will always ask the user for permission before applying
preferences found in the 

`../client/src/protected_prefs.json`

file.  This is generally done to prevent a package from being able to override
accessibility settings required by the user.  However, the preferences listed
in 

`../client/src/prohibited_prefs.json`

are **NEVER** set by an external package load, and are always filtered out.
This is to prevent an external package from 'taking over' things like the
launcher menu.

# Allowable Values

In general, the LociTerm specific UI options are run through the browser CSS
engine, and can take any valid CSS.  **However, this may change in the
future.** you must resist the urge to use css var() statements that refer to
calculated or 'internal' values!  Looking at the `default_values.json` file,
you'll see that many of the options do refer to `var()` values in the `--ui-*`
section.  While it is OK to reference those in the `default_values.json` file,
they are **not** guaranteed to work in an externally published package file.

Also note, items under the `xtermoptions.*` section are specific to the
xterm.js module, and are documented elsewhere.  They typically are **not** css
values.  See the xterm.js library docs for specifics.

# Including a Menu

The package format allows including a set of menu definitions.  The json block
defining the menu set is placed at `menu.inline` in the package object, and the
format is the same as for the loci.menu GMCP protocol.

It is probably a better idea for a game to use the loci.menu GMCP protocol to
send menu definitions inline, rather than to provide an external package,
whenever possible.  This allows the game to update the menus, and is one less
thing for the player to keep track of.
