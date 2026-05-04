## Telnet over WebSocket Support in LociTerm

LociTerm has the ability to speak MUD Telnet over WebSocket to games that
provide an endpoint URL for the protocol.   

WebSocket support is fairly simple.   When LociTerm makes a conenction to a
WebSocket URL, it will send a protocol upgrade request via the
Sec-WebSocket-Protocol parameter for one of the protocols listed in the locid
config file under the \[game\] sws_protocol field.  By default, locid asks for
an upgrade to the "telnet" or "binary" protocols.   If the server accepts one
of the offered protocols, the server is expected to send and receive Telnet
protocol data in BINARY WebSocket frames.  Because Telnet is a binary protocol,
utf-8 text mode WebSocket frames are NEVER sent.

## Framing

Telnet is a byte streaming protocol, and WebSocket is a framed message passing
protocol.  For efficiency, the larger chunks of the Telnet byte stream data may
be buffered into WebSocket binary frames, but doing so is not required.  The
resulting WebSocket messages may be as small as a single byte, or as large as
WebSocket permits.  The resulting WebSocket messages do **not** need to contain
"complete lines", even if the Telnet protocol is running in line mode. 

The Telnet over WebSocket protocol assumes that each end is re-assembling the
Telnet byte stream from WebSocket messages in much the same way that a client
or server re-assembles the stream using OS level multi-byte read() and write()
calls.  In fact, the WebSocket messages may correspond directly to OS level
multi-byte reads and writes.

## URL Format

The format of a Telnet over WebSocket url is as follows:

<scheme>://<host><:port>\]/<path>

The <scheme> is either "ws" for unencrypted websocket, or "wss" for encrypted
websocket.  

The <host> component is a standard host name.

The \[:<port>\] is optional, and specifies the port of the websocket server.
Note that because WebSocket is an HTTP extension protocol, the default port for
ws: is 80, and the default for wss: is 443. 

The <path> component is an arbitrary url path to the websocket server.  A game
may choose to put 'telnet' into the path to indicate to the user that the
Telnet over WebSocket protocol is in use, but it is not required.

Example Telnet WebSocket URL:

- wss://last-outpost.com:4006/
- wss://last-outpost.com/ws/telnet/
- ws://localhost:3000/
- wss://dev.cryosphere.org:4443/telnet/ 

## Recommendations for Game Servers

**Implementing a WebSocket endpoint for your game will enable future web
browser clients to connect to your game directly, without going through a 3rd
party telnet proxy service.**

It is **strongly recommended** that game servers should implement the encrypted
wss scheme.  Because of web browser connection security constraints, web
clients operating in a secure context from an https: site will **only** be able
to directly connect to wss: URL's.

(Note that as of LociTerm version 2.17.0, both ws: and wss: WebSocket
connections are made from the locid server and not directly from the browser.
Future versions of LociTerm may provide an additional option for
direct-from-browser connectivity when the wss: protocol is available.)

Regardless of the compression offered within the Telnet protocol itself, Telnet
WebSockets are encouraged to implement per-message websocket compression.
However, it is valid to run a Telnet level compression algorithm even when
permessage compression is enabled at the WebSocket level.

Games should accept the Sec-WebSocket-Protocol name "telnet" whenever possible,
to allow clients to automatically detect that the websocket is indeed expecting
Telnet.

If it is not possible to specify 'telnet' as a valid Sec-WebSocket-Protocol,
the game server should try to include 'telnet' somewhere in the URL path to
indicate to the user that it is a telnet over websocket endpoint.

Servers that implment the MSSP protocol should report a list of Telnet over
WebSocket endpoint urls via the WEBSOCKET variable.  This is an MSSP array type
variable, using the standard convention of reporting the 'most important' value
last.

## Websockify Proxy

Setting up a basic unencrypted websocket proxy is easy with websockify.
Running:  
  
websockify 3000 localhost:4000

Will set up a proxy on the local system that forwards websocket requests coming
into port 3000 to the game running locally on port 4000.   In this case, the
local WebSocket URL for connecting to the game would look like:

ws://localhost:3000

The standard telnet URL would look like:

telnet://localhost:4000

(Note that websockify does not allow setting the Sec-WebSocket-Protocol.  It
defaults to 'binary'.  LociTerm's default protocol list is "telnet,binary", so
it should be able to talk to websockify proxies without modfication.)
