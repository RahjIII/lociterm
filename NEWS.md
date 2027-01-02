## What's New

### Version 2.26.2
- loci_clihelper, respect and echo the server's announce setting.

- loci_clihelper, added 'history' config switch, and modified the 'complete'
  config switch.  'History' controls up/down arrow history completion requests,
  'complete' now only controls tab/shiftTab.

- Char.Vitals, better session saving of the data for mobile tab-switching.

- netstat shows proxy connected hosts.

### Version 2.26.0
- Added basic GMCP Char.Vitals support for simple ranged values.

- Added preference for disabling gmcp loci.clihelper typing announcements.

### Version 2.25.2
- Added locid server side GMCP filtering, to support interception and logging
  of server generated Core.Supports.Set message

- Forced ALPN (Application Layer Protocol Negotiation) to use http/1.1 for
  WebSockets instead of h2, becuase common deployments don't understand http2
  websocket protocol yet.  (nginx proxies in particular)

### Version 2.23.0
- Added Loci.Clihelper GMCP module.

- GMCP template has changed.  Client generated GMCP messages should be
  registered with addCommandOut, server side message with addCommandIn.  This
  was done mostly for code orgainzation and stats processing.

### Version 2.23.0
- Added WEBSOCKET SSL and PORT MSSP data to the server search function.

- Added a clipboard select button to the endpoint selector.

### Version 2.22.2
- Changed the extendedAnsi 256 palette algorithm from cielab to oklab color
  space, and made the 24 indexed greys more harmonious with the greys in the
  216 colorcube.

### Version 2.22.0
- The 'recently updated' game criteria have changed slightly, to keep games
  that do a nightly codebase version bump from always showing up on the hotness
  list.

### Version 2.21.0
- Made the extendedAnsi 256 palette more harmonious with the base8 palette.

### Version 2.20.9
- Added a 'Scroll on PageUp/Down keypress' in nerfbar.

### Version 2.20.8
- Added a 'Scroll on Output' terminal setting.

### Version 2.20.7
- Added Ctrl-F6 binding to mimic Ctrl-m binding, for main menu navigation.

### Version 2.20.6
- Fixed a pair of OSC8 parsing bugs that were returning a query string.

### Version 2.20.5
- Added initial documentation for package format.

### Version 2.20.0
- Login Manager rewrite, support for Char.login 2 GMCP protocol.

- Dropped support for text-paste login and password.

### Version 2.19.0

- User Interface menu re-organized.  Terminal Settings moved into the User
  Interface menu.

- Live launcher menu button preference.  The 'gear menu' is now called the
  'launcher', and by default it looks like a standard stacked menu icon instead
  of the old svg gear icon.  If the game provides an MSSP ICON, that icon is
  used as the menu icon while the game connection is up.

- Auto collapsing menubox preference.  After losing focus and fading into the
  background, the menubox can auto collapse down to a single icon to further
  save screen space.

- External theme/configuration package support available in client and on url.
  **Documentation for the package format is TBD.**

- Themes can support external google style web-fonts.

- Nerfbar has new option to hide extra touch controls.

- Terminal has options for scroll-on-input and the scrollback buffer size.

- Connection re-establishment has been improved on mobile browsers, should be
  more transparent and faster to resume after a client freeze event.

- Added new stock themes with external font loads.

### Version 2.18.0

- Stopped saving every single MSSP data blob in the MSSP table.  Now saving
  only the most up to date MSSP data there, and a diff from the previous data
  in MSSP_HISTORY.  (Its a *lot* less data to save.)

### Version 2.17.0

- Major change to backend database to support generic url endpoints instead of
  the host,port,ssl tuple.

- Added Telnet over WebSocket support to server.

- Added search bar to server list window.

- Removed 'default game' requirement.  Server can direct the client to the
  server list selector instead, when default game is set to 'none'.

- Fixed bug where some window types did not focus an item, and were not
  keyboard navigable.

### Version 2.16.0

- Added a db table for saving the greeting splash screen text, and a command
  flag to force a rescan of a gameid.  This is currently just to help out with
  the game suggestion review process, but the splash screen data might be
  useful for something later too.

### Version 2.15.0

- Added 'scan-force' option to locid to force a refresh of the DOWN hosts in
  the database without needing to update the [scan] portion of the config file.

- Removed the requirement that the configured log-file be writable before locid
  can do anything.

### Version 2.11.0

- Added optional "Keep Command Selected" behavior to the nerfbar line editor.
  Instead clearing the input after it is sent, the input is selected and left
  in the buffer so that: 'Enter' will re-send the same command; hitting the
  'down history' arrow will erase the command; and any other keystroke should
  overwrite the selection.  (Keeping the last command in the line editor is a
  non-standard behavior in a traditional line mode Telnet client, but it is a
  common behavior in many line-mode-only MUD clients that MUD players have
  grown accustomed to, and have requested.)

- Added additional Ctrl-M shortcut and keyboard focus management.  Ctrl-M will
  jump between the terminal / line editor and the menubox.  Any non menu
  navigation keystrokes made while the menubox or a submenu is active will
  automatically focus and go to the terminal.


### Version 2.10.0

- Logout menu has changed to support a fast game reload (game disconnect
  followed by game reconnect) option.  Also zvailable as Alt-R keyboard
  shortcut withing the nerfbar line editor interface.

- Added an explicit client reload option to the logout menu to request fresh
  client code from the locid server.  Normally the client code detects a change
  in locid server version, but reload option can be useful for development.

### Version 2.9.0

- Rework of libtelnet to support MCCP2 and MCCPX-draft compression protocols.

### Version 2.6.0

- Reworked keyboard accessibility for the button grid and side menus.
- Added Ctrl-m shortcut to jump focus to the Client Settings menu.
- Added ARIA hinting around the newly keyboard navigable menus.
- Fixed a layout bug that caused popup menu buttons to not have the same button
  height as the grid menu buttons.

### Version 2.5.2

- Tweaks and bugfixes for GMCP Client.Media sound and music.

### Version 2.5.0

- Added support for GMCP Client.Media sound and music.

### Version 2.4.0

- bugfix to keep the line mode password from echoing
- added OSC8 send: and prompt: hyperlink parser

### Version 2.3.1

- Added terminal state restoration on refresh.
- Better end-to-end CHARSET support.

### Version 2.3.0

- Added network stats monitor
- Re-worked the preferences manager.
- Split control for text size into Terminal and Menu prefs.
- Added Line Spacing to terminal size
- Added "Enhance Contrast" min contrast ratio control.
- Added "Bold is Bright" control.
- Moved CRT Filters into User Interface
- Added control to Hide Scroll Bar
- Added Terminal Settings for local line mod, line mode echo, local cmd chains.
- Added control for Backspace to send DEL or BS
- Added terminal character set encoding selector

### Version 2.2.0

- First version with locibot db scanner.

### Version 2.1.0

- First public relase of LociTerm 2 source!
- Many improvements over LociTerm 1, too many to list here.

### Version 2.0.x

- No public release.

### Version 1.9.0 

- Relased as a .tgz on LO pubcode archive.
- Ran well for a long time!

### Version 1.0.0 and earlier...

- Ancient History.
