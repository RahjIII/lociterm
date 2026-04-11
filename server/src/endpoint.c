/* endpoint.c - <comment goes here> */
/* Created: Sun Feb 22 11:32:17 AM EST 2026 malakai */
/* Copyright © 2026 Jeffrika Heavy Industries */
/* $Id: $ */

/* Copyright © 2022-2026 Jeff Jahr <malakai@jeffrika.com>
 *
 * This file is part of LociTerm - Last Outpost Client Implementation Terminal
 *
 * LociTerm is free software: you can redistribute it and/or modify it under
 * the terms of the GNU Lesser General Public License as published by the Free
 * Software Foundation, either version 3 of the License, or (at your option)
 * any later version.
 *
 * LociTerm is distributed in the hope that it will be useful, but WITHOUT ANY
 * WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS
 * FOR A PARTICULAR PURPOSE.  See the GNU Lesser General Public License for
 * more details.
 *
 * You should have received a copy of the GNU Lesser General Public License
 * along with LociTerm.  If not, see <https://www.gnu.org/licenses/>.
 */

#include <glib.h>
#include <stdio.h>
#include <ctype.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <libwebsockets.h>
#include <json-c/json.h>

#include "debug.h"
#include "proxy.h"

#include "endpoint.h"

/* local #defines */
#define EP_WSS_PRIO 120
#define EP_TELNETS_PRIO 110
#define EP_TELNET_PRIO 100
#define EP_WS_PRIO 90

/* structs and typedefs */

/* local variable declarations */

/* local function declarations */
char *loci_endpoint_to_url(endpoint_req_t *req);
endpoint_req_t *endpoint_normalize(proxy_conn_t *pc,endpoint_req_t *req);
endpoint_req_t *loci_endpoint_from_game_host(proxy_conn_t *pc, char *hostname, int port, int ssl);
endpoint_req_t *loci_endpoint_from_url(proxy_conn_t *pc,char *url);
endpoint_req_t *new_endpoint_req(void);
void free_endpoint_req(endpoint_req_t *req);

/* code starts here. */

/* create a new endpoint */
endpoint_req_t *new_endpoint_req(void) {
	endpoint_req_t *n;

	n = (endpoint_req_t *)malloc(sizeof(endpoint_req_t));
	memset(n, 0, sizeof(*n));  

	return(n);
}

/* free an endpoint */
void free_endpoint_req(endpoint_req_t *f) {

	if(!f) return;
	if(f->scheme) free(f->scheme);
	if(f->host) free(f->host);
	if(f->path) free(f->path);
	if(f->lws_method) free(f->lws_method);

	free(f);
}

/* return a duplicate copy of an endpoint.  caller owns returned data. */
endpoint_req_t *loci_endpoint_dup(endpoint_req_t *s) {

	endpoint_req_t *d = new_endpoint_req();

	d->scheme = (s->scheme)?strdup(s->scheme):NULL;
	d->host = (s->host)?strdup(s->host):NULL;
	d->path = (s->path)?strdup(s->path):NULL;
	d->lws_method = (s->lws_method)?strdup(s->lws_method):NULL;
	d->url = (s->url)?strdup(s->url):NULL;

	d->port = s->port;
	d->use_ssl = s->use_ssl;
	
	return(d);

}



/* url must be an absolute URI */
endpoint_req_t *loci_endpoint_from_url(proxy_conn_t *pc,char *url) {

	char *host = NULL;
	char *scheme = NULL;
	char *path = NULL;
	int port = 0;
	GError *error = NULL;
	endpoint_req_t *req = NULL;

	if(!url || !*url) {
		return(NULL);
	}

	if(!g_uri_is_valid(url,G_URI_FLAGS_SCHEME_NORMALIZE,&error)) {
		locid_debug(DEBUG_DB,pc,"invalid uri '%s' %s",url,error->message);
		g_error_free(error);
		return(NULL);
	}

	if (!g_uri_split ( 
		url,
		G_URI_FLAGS_SCHEME_NORMALIZE,
		&scheme, NULL,
		&host, &port, &path,
		NULL, NULL,
		&error) 
	) {
		locid_debug(DEBUG_DB,pc,"'%s' %s",url,error->message);
		g_error_free(error);
		return(NULL);
	}

	if( (host==NULL || *host=='\0') ||
		(scheme==NULL || *scheme=='\0') ||
		(path==NULL)
	) {
		locid_debug(DEBUG_DB,pc,"'%s' invalid endpoint url.",url);
		return(NULL);
	}

	/* enforce lowercase on scheme and host. Path is case sensitive, so leave it alone. */
	GString *tmp;
	tmp = g_string_new_take(host);
	tmp = g_string_ascii_down(tmp);
	host = g_string_free_and_steal(tmp);

	tmp = g_string_new_take(scheme);
	tmp = g_string_ascii_down(tmp);
	scheme = g_string_free_and_steal(tmp);

	req = new_endpoint_req();
	req->host = host;
	req->scheme = scheme;
	req->path = path;
	req->port = port;

	if(!endpoint_normalize(pc,req)) {
		free_endpoint_req(req);
		return(NULL);
	}
		
	locid_debug(DEBUG_DB,pc,"'%s' ok %s (%s) %d %s %s",
		url,
		req->scheme,
		(req->lws_method)?req->lws_method:"websocket",
		req->port,req->host,req->path,req->lws_method
	);

	return(req);
}

/* add the use_ssl and lws_method parameters, and fix the port if needed.
 * Returns NULL on error, or req on success.*/
endpoint_req_t *endpoint_normalize(proxy_conn_t *pc,endpoint_req_t *req) {
	if(!req) return(NULL);

	if(req->lws_method) free(req->lws_method);
	req->lws_method = NULL;

	if(req->url) free(req->url);
	req->url = NULL;

	/* parse the scheme.  */
	if(!strcmp(req->scheme,"telnet")) {
		req->lws_method = strdup("RAW");
		if(req->port==-1) {
			req->port = 23; /* default port, glib doesn't know it */
		}
		req->priority = EP_TELNET_PRIO;
	} else if(!strcmp(req->scheme,"telnets")) {
		req->lws_method = strdup("RAW");
		req->use_ssl = 1;
		if(req->port==-1) {
			req->port = 992; /* default port, glib doesn't know it */
		}
		req->priority = EP_TELNETS_PRIO;
	} else if(!strcmp(req->scheme,"wss")) {
		req->use_ssl = 1;
		req->lws_method = NULL;
		req->priority = EP_WSS_PRIO;
	} else if(!strcmp(req->scheme,"ws")) {
		req->use_ssl = 0;
		req->lws_method = NULL;
		req->priority = EP_WS_PRIO;
	} else {
		locid_debug(DEBUG_DB,pc,"'%s' unsupported scheme.",req->scheme);
		return(NULL);
	}
	if(!req->host || *req->host=='\0') {
		locid_debug(DEBUG_DB,pc,"'%s' missing hostname.",req->host);
		return(NULL);
	}
	if( (req->port < 1) || (req->port > 65535) ) {
		locid_debug(DEBUG_DB,pc,"'%d' invalid port",req->port);
		return(NULL);
	}
	req->url = loci_endpoint_to_url(req);
	return(req);
}

/* for compatibility with legacy telnet only connect */
endpoint_req_t *loci_endpoint_from_game_host(
	proxy_conn_t *pc, char *hostname, int port, int ssl
) {

	endpoint_req_t *req = NULL;

	req = new_endpoint_req();
	req->host = strdup(hostname);
	if(ssl) {	
		req->scheme = strdup("telnets");
	} else {
		req->scheme = strdup("telnet");
	}
	req->path = strdup("");
	req->port = port;

	if(!endpoint_normalize(pc,req)) {
		free_endpoint_req(req);
		return(NULL);
	}
		
	locid_debug(DEBUG_DB,pc,"ok %s (%s) %d %s %s",
		req->scheme,
		(req->lws_method)?req->lws_method:"websocket",
		req->port,req->host,req->path,req->lws_method
	);

	return(req);
}

/* turn an enpoint_req_t back into a url string. caller owns returned data */
char *loci_endpoint_to_url(endpoint_req_t *req) {

	char *url = NULL;

	if(!req) return(NULL);
	if(!req->host) return(NULL);

	url = g_uri_join(
		G_URI_FLAGS_SCHEME_NORMALIZE,
		req->scheme, NULL,
		req->host, req->port, req->path,
		NULL, NULL
	);

	return(url);
}
