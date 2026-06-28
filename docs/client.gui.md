# GMCP Client.GUI 2
-------------------

# Client must support:  "Client.GUI 2"

## Compatibility with "Client.GUI 1"

If client claims support for Client.GUI 1 or 2, the server MAY send
Client.GUI messages suggesting a link to an external "package" file, sent
at any time during the connection and at the server's discretion, if the
server determines that an appropriate package may be available for the
client.

Upon receipt of a Client.GUI message from the server, the client MAY choose
to download and apply a package suggested by the server, in whole or in
part, with or without user intervention, and without sending any
acknowledgement to the server.

## Additional requirements for "Client.GUI 2"

### Sever Side

The server SHOULD make its initial determination that an appropriate
package exists for a client based on the client identifier that was sent by
the client during the client's Core.Hello announcement.  

The Client.GUI message from the server is extended to contain a "Client"
field to indicate which client the package suggestion was intended for.
The field has the same format as the Client field in the Core.Hello
message.

The contents of a suggested package are intended to be in a format that has
significance to a compatible client.  The contents of the package are NOT
limited to "Graphic User Interface" elements, and may contain ANY type of
data that may or may not be useful for client customization.  The format of
the package file is not otherwise defined.  While the server SHOULD make an
effort to determine that a package is appropriate for the identified
client, it is up to the client to determine if the suggested package is
appropriate or desirable.

The suggested package URL method MUST be `https:`, and the URL MUST point
to a location that supports Cross-Origin Resource Sharing (CORS).

For development purposes *only*, the URL method for the suggestion MAY be
relaxed to `http:` or any other URL method, but note that **web based
clients have additional security constraints that may prevent the use of
non-HTTPS, non-CORS URLs**.

### Client Side

The client is extended with a single new message, `Client.GUI.Hello`, which
may be sent at any time during the life of the connection.

Clients supporting multiple package formats may request additional
suggestions from the server by sending one or more Client.GUI.Hello
messages.  The Client.GUI.Hello message body, if present, has the same
format as the Core.Hello message.  The server MAY respond with a Client.GUI
message containing a package that it has determined may be appropriate for
the client identifier provided in the Client.GUI.Hello message.

Clients may additionally request that the server send an unfiltered set of
ALL of the packages that it supports, regardless of the appropriateness of
the package to the client, by sending Client.GUI.Hello message with no
"client" value specified.  The server is expected to respond with
individual Client.GUI messages for every package that it has knowledge of.

# Server to Client messages:

```
"Client.GUI" {
    "client": "typeof string", // strongly encouraged
    "version": "typeof string", // optional
    "url": "typeof string" // optional
}
```

- `client` is the same format as the `Client` field in a Core.Hello
announcement.  It indicates the client type that the package is intended for,
and may be used by the client to decide if a package is worth downloading for
inspection.  For compatibility with `Client.GUI 1`, when `Client` is NOT
present, it is up to the receiver to determine what kind of package the url
points to, by filename or mimetype, or by inspection.  (*Note that
`Client.GUI 1` was almost exclusively used by the Mudlet MUD client.  Mudlet
packages typically end with the `.mpackage` extension.*)

- `version` is the package version, as specified in Client.GUI 1

- `url` is the location of the package suggestion, served over HTTPS from a
CORS aware web server.  If `url` is not present, it serves as an explicit
indication that no suggestion exists for the client.

- A message with an empty body ( {} ) serves as an optional explicit
notification that no other suggestions are forthcoming at this time. 

The server MAY send the `Client.GUI` message at any time, and any number of
times, with different suggestions.  It SHOULD be sent, unsolicited, and
early in the connection, with a suggestion that is based on the client
identifier that was provided in the client's initial `Core.Hello` message.

It MAY be sent in response to a client's `Client.GUI.Hello` message, based
on an alternate `Client` identifier specified in that client message.

It MAY be sent multiple times in response to a client's `Client.GUI.Hello`
when the `Client` identifier is left out of the message, so as to provide
the client with an unfiltered set of packages that are known to the server.
The server MUST include the `Client` label to indicate which client the
package is intended for.  When the full list of suggestions has been sent,
the server SHOULD send a `Client.GUI` message with an empty body as a list
terminator.

It generally SHOULD NOT be sent multiple times with different `Client`
types and suggestions as a way "to send the whole list" unless it is
requested by a client's `Client.GUI.Hello` message.

# Client to Server messages: 

```
    "Client.GUI.Hello" { 
        "client": "typeof string", // optional
        "version": "typeof string" // optional
    }
```

- `Client` is optional.  If present, it is in the same format as the `Client`
field in a Core.Hello request, and indicates the client's desire to receive a
suggestion for a compatible package, should one exist.  If NOT present, it
indicates that client would like to be sent an unfiltered list of all of the
packages known to the server.

- `Version` is optional.  If present, it is in the same format as the `Version`
field in a Core.Hello request, and MAY be used by the server to determine if
an appropriate package suggestion exists ONLY IF the `Client` value is also
present.  It is ignored otherwise.

# Example usage

## Compatibility with `Client.GUI 1`

Client includes "Client.GUI 2" in its supports list. (Client may include both
"Client.GUI 1, Client GUI 2" to indicate that both variants are supported, but
servers typically seem to ignore the version number.)

Server sends unsolicited message:

```
    Client.GUI: {
        "url":"https://mygame.com/MyMUD/MyMUDMudletGUI/rel/125/MyMUD.mpackage",
        "version":"125"
    }
```

No 'Client' header is present, so it is left up to the client to decide if the
package is worth downloading.


## Server has a suggestion based on Core.Hello from client.

Client Core.Hello looked like:

```
Core.Hello {
    "client": "DirtClient",
    "version":"3.0.0"
}
```

Server has a package suggestion for DirtClient, server sends unsolicited
message:

```
    Client.GUI: {
        "client": "DirtClient",
        "url":"https://mygame.com/pkgs/dirtclient.drt",
        "version":"1"
    }
```

## Client supports multiple package types

Client Core.Hello looked like:

```
Core.Hello {
    "Client": "DirtClient",
    "Version":"4.18.6"
}
```

Server has a package suggestion for DirtClient, server sends unsolicited
message:

```
    Client.GUI: {
        "client": "DirtClient",
        "url":"https://mygame.com/pkgs/dirtclient.drt",
        "version":"1"
    }
```

Client also supports Mudlet post 3.0.0 and VibraMUD packages. Client sends:

```
    Client.GUI.Hello {
        "client": "Mudlet",
        "version":"3.0.0"
    }

    Client.GUI.Hello {
        "Client": "VibraMUD"
    }
```

Server has a Mudlet suggestion but no VibraMUD suggestion.  Server replies:

```
    Client.GUI: {
        "client": "Mudlet",
        "url": "https://mygame.com/MyMUD/MyMUDMudletGUI/rel/125/MyMUD.mpackage",
        "version": "125"
    }

    Client.GUI {
        "client": "VibraMUD"
    }
```

## Client requests unfiltered list of all package suggestions.

Client sends:

```
    Client.GUI.Hello {}
```

Server responds with what it has:

```
    Client.GUI: {
        "client": "Mudlet",
        "url":"https://mygame.com/MyMUD/MyMUDMudletGUI/rel/125/MyMUD.mpackage",
        "version":"125"
    }

    Client.GUI {
        "client": "LociTerm",
        "url":"https://mygame.com/MyMUD/lociterm/loci.json",
        "version": "1"
    }

    Client.GUI {
        "client": "DarkWizardry",
        "url":"https://mygame.com/MyMUD/mudvault/fancygui.dwp",
        "version": "1"
    }
```
Then server indicates it is done listing the suggestions with an empty message.

```
    Client.GUI {}
```

## Client wants explicit confirmation that no package suggestion exists for it.

Client Core.Hello looked like:

```
    Core.Hello {
        "client": "VibraMUD",
        "version":"8.23.2"
    }
```

Server does NOT have a VibraMUD package suggestion.  It could have sent an
Client.GUI message with no URL, but that is optional and it chose not to.
Client really wants to be sure, so it sends:

```
    Client.GUI.Hello {
        "client": "VibraMUD",
        "version":"8.23.2"
    }
```

Server explicitly confirms it has no suggestion for VibraMUD with:

```
    Client.GUI {
        "client": "VibraMUD"
    }
```

