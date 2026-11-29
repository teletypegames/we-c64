/* A network driver for the tests without a network: an HTTP/1.0 server in
 * the process that serves a folder, as nginx answers the C64.
 *
 * /C64/NOLENGTH.PRG is answered without a Content-Length, as an older or odd
 * server might; /C64/LEADING.PRG with an empty line before the status line,
 * as a modem's CONNECT line can leave one; /C64/TRAILING.PRG with NO CARRIER
 * after the body, as a modem adds when the server hangs up; a request
 * without a Host header gets a 400, a missing file a 404, port 1 is
 * refused. Every answer starts with one NET_WAIT and comes in pieces of at
 * most 300 bytes. */
#ifndef WE64_NET_FAKE_H
#define WE64_NET_FAKE_H

#include "net.h"

extern const NetDriver net_fake;

/* The folder served as the root of the server. */
void net_fake_serve(const char *folder);

#endif
