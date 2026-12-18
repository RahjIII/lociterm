/* client.c - LociTerm client side protocols */
/* Created: Sun May  1 10:42:59 PM EDT 2022 malakai */
/* $Id: client.c,v 1.18 2024/09/19 17:03:30 malakai Exp $*/

/* Copyright © 2022 Jeff Jahr <malakai@jeffrika.com>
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

#include <libwebsockets.h>
#include <glib.h>
#include <json-c/json.h>
#include <sys/socket.h>

#include "debug.h"
#include "proxy.h"
#include "connect.h"
#include "gamedb.h"
#include "locid.h"
#include "endpoint.h"
#include "scan.h"

#include "client.h"

/* structures and types */

/* local function declarations */
int loci_client_parse(proxy_conn_t *pc, char *in, size_t len);
void loci_client_send_cmd(proxy_conn_t *pc, char cmd, char *in, size_t len);
int loci_client_json_cmd_parse(proxy_conn_t *pc,char *in, size_t len);
void loci_client_send_key(proxy_conn_t *pc);
void loci_client_game_list(proxy_conn_t *pc, char *msg);
void loci_client_more_info(proxy_conn_t *pc, char *msg);
void loci_client_afk(proxy_conn_t *pc, char *msg);

/* locals */

/* functions */

client_conn_t *new_client_conn() {
	client_conn_t *n;

	n = (client_conn_t *)malloc(sizeof(client_conn_t));
	/* lws example code always does this memset to clear its embedded struct lws's. Doesn't
	 * hurt to do it to the whole game_conn_t.*/
	memset(n, 0, sizeof(*n));  

	n->wsi_client = NULL;
	n->client_q = g_queue_new();
	n->client_state = PRXY_INIT;
	n->connections = 0;

	n->ios = iostat_new();

	n->hostname = NULL;
	n->hostforwarder = NULL;
	n->width = 80;
	n->height = 25;
	n->useragent = NULL;
	n->requested_game = NULL;

	n->pc = NULL;

	return(n);

}

void free_client_conn(client_conn_t *f) {

	if(f->wsi_client) {
		lws_set_opaque_user_data(f->wsi_client, NULL);
		lws_wsi_close(f->wsi_client, LWS_TO_KILL_SYNC);
		f->wsi_client = NULL;
	}

	if(f->client_q) {
		empty_proxy_queue(f->client_q);
		g_queue_free(f->client_q);
		f->client_q = NULL;
	}

	if(f->ios) iostat_free(f->ios);
	f->ios = NULL;

	if(f->hostname) free(f->hostname);
	f->hostname = NULL;

	if(f->hostforwarder) free(f->hostforwarder);
	f->hostforwarder = NULL;
	
	if(f->useragent) g_free(f->useragent);
	f->useragent = NULL;

	if(f->requested_game) json_object_put(f->requested_game);
	f->requested_game = NULL;

	f->pc = NULL;
	free(f);
	return;

}

/* reads loci client protocol messages and acts on them. */
int loci_client_parse(proxy_conn_t *pc, char *in, size_t len) {

	int width = 80;
	int height = 25;
	char *s;
	int gameno=0;
	char *uuid;
	int ret;

	char *msg = in+1;
	size_t msglen = len-1;

	if (!in || !len) {
		return(-1);
	}

	switch (*in) {
		case HELLO: 
			break;
		case TERM_DATA:
			loci_game_send(pc,msg,msglen);
			break;
		case GMCP_DATA:
			loci_game_send_gmcp(pc,msg,msglen);
			break;
		case RESIZE_TERMINAL:
			width = 80;
			height =25;
			s = (char *)malloc(len);
			memset(s, 0, len);  
			memcpy(s,msg,msglen);
			if( (sscanf(s,"%d %d",&width,&height)==2) ) {
				pc->client->width = width;
				pc->client->height = height;
			}
			free(s);
			loci_game_send_naws(pc);
			locid_debug(DEBUG_CLIENT,pc,"Terminal resized to (%dx%d)", 
				pc->client->width,pc->client->height
			);
			break;

		case CONNECT: {
			/* the msg is a null terminated json encoded blob of data.  See
			 * loci_connect_verbose() for the expected content of that blob. */
			s = (char *)malloc(len);
			memset(s, 0, len);  
			memcpy(s,msg,msglen);
			ret = loci_connect_verbose(pc,s);
			free(s);
			pc->client->connections++;
			return(ret);
		} break;
		case DISCONNECT:
			locid_debug(DEBUG_CLIENT,pc,"client requested game close.");
			loci_game_shutdown(pc);
			break;
		case COMMAND:
			loci_client_json_cmd_parse(pc,msg,msglen);
			break;
		case GAME_LIST:
			s = (char *)malloc(len);
			memset(s, 0, len);  
			memcpy(s,msg,msglen);
			loci_client_game_list(pc,s);
			free(s);
			return(0);
		case MORE_INFO:
			s = (char *)malloc(len);
			memset(s, 0, len);  
			memcpy(s,msg,msglen);
			loci_client_more_info(pc,s);
			free(s);
			return(0);
		case NETSTAT:
			loci_client_send_netstat(pc);
			return(0);
		case CHARSET:
			s=strndup(msg,msglen); /* make zero terminated */
			/* inform the game of client side change*/
			loci_proxy_set_charset(pc,s);
			loci_game_send_charset(pc);
			free(s);
			return(0);
		case AFK:
			s = (char *)malloc(len);
			memset(s, 0, len);  
			memcpy(s,msg,msglen);
			loci_client_afk(pc,s);
			free(s);
			return(0);
		case OLD_LOCITERM:
			locid_info(pc,"Ooops!  Old lociterm1x protocol detected?",*in);
			char *ooops = "Please refresh the page!\r\n";
			loci_client_send_cmd(pc,OLD_LOCITERM_OUTPUT,ooops,strlen(ooops));
			return(0);
		default:
			/* You might be tempted to return(-1) here to hang up on the bogus
			 * client.  But holding the connection open (and dead) keeps him
			 * from calling back immediately. */
			locid_info(pc,"Protocol Error! Unimplemented client command. %d",*in);
			return(0);
	}
	return(*in);
}

void loci_client_send_cmd(proxy_conn_t *pc, char cmd, char *in, size_t len) {

	proxy_msg_t *msg;
	uint8_t *data;

	/* if there's no proxy, fugeddabout it.*/
	if(!pc) return;

	/* if there is a scanner, route the cmd to the mock client. */
	if(pc->scanner) {
		return(loci_scanner_send_cmd(pc,cmd,in,len));
	}

	if(!(pc->client)) return;

	/* notice we over-allocate by LWS_PRE + rx len */
	msg = (proxy_msg_t *)malloc(sizeof(*msg) + LWS_PRE + sizeof(char) + len);
	data = (uint8_t *)&msg[1] + LWS_PRE;
	memset(msg, 0, sizeof(*msg));
	msg->len = sizeof(char) + len;
	/* first byte of data is the cmd. */
	*data = cmd;
	/* The rest is the message. */
	memcpy(data+1,in,len);
	/* put it on the client q and request service. */
	g_queue_push_tail(pc->client->client_q,msg);
	if(pc->client->wsi_client) {
		lws_callback_on_writable(pc->client->wsi_client);
	}
	return;
}

/* send regular terminal data to the client. */
void loci_client_write(proxy_conn_t *pc, char *in, size_t len) {
	loci_client_send_cmd(pc,TERM_DATA,in,len);
	loci_proxy_write_greeting(pc,in,len);
}

/* send the reconnection key to the client. */
void loci_client_send_key(proxy_conn_t *pc) {

	json_object *r;
	json_object *db;
	char *jstr;

	r = json_object_new_object();
	json_object_object_add(r,"reconnect",
		json_object_new_string(loci_get_game_uuid(pc))
	);

	char *ep = loci_get_game_endpoint_url(pc);
	if(ep) {
		json_object_object_add(r,"endpoint",json_object_new_string(ep));
	}

	db = pc->game_db_entry;
	if(db) {
		json_object_object_add(r,"icon",json_object_get(json_object_object_get(db,"icon")));
	}

	jstr = json_object_to_json_string(r);

	loci_client_send_cmd(pc,CONNECT,jstr,strlen(jstr));
	locid_debug(DEBUG_CLIENT,pc,"sent reconnect '%s'",jstr);
	json_object_put(r);

}


void loci_client_send_connectmsg(proxy_conn_t *pc, char *state, char *msg) {

	json_object *r;
	json_object *db;
	char *jstr;

	r = json_object_new_object();
	if(state) {
		/* valid states understood by the client are: approved banned checking
		 * default reconnect select suggest */
		json_object_object_add(r,"state",json_object_new_string(state));
	}
	if(msg) {
		json_object_object_add(r,"msg",json_object_new_string(msg));
	}
	jstr = json_object_to_json_string(r);

	loci_client_send_cmd(pc,CONNECT,jstr,strlen(jstr));
	locid_debug(DEBUG_CLIENT,pc,"sent connectmsg '%s'",jstr);
	json_object_put(r);

}




/* main LWS callback for the webclient side of the proxy. */
int callback_loci_client(struct lws *wsi, enum lws_callback_reasons reason,
			 void *user, void *in, size_t len)
{
	proxy_conn_t *pc;
	proxy_msg_t *msg;
	proxy_msg_t *nextmsg;
	proxy_msg_t *newmsg;
	uint8_t *data;
	int m, a;
	char buf[4096];
	int buflen;
	int n;

	/* pc is stored in the wsi user data area.  fetch it.  (pc may come back
	 * NULL on the first time this is called, but that's ok.)*/
	pc = (proxy_conn_t *)lws_get_opaque_user_data(wsi);

	locid_debug(DEBUG_EVENTNO,pc,"event %d %s",reason,locid_lws_decode(reason));

	/* any event triggers a timeout check. */
	if(pc && (get_game_state(pc) == PRXY_BLOCKING) ) {
		security_enforcement(pc);
	}

	switch (reason) {
	case LWS_CALLBACK_ESTABLISHED:
		/* A web client has called into the proxy for the first time, and
		 * connection was established.  Set up the proxy! */

		/* create a new proxy connection object and add it as the user data for this wsi */
		pc = new_proxy_conn(); 
		set_client_state(pc,PRXY_UP);
		lws_set_opaque_user_data(wsi, pc);
		locid_info(pc,"New proxy connection [%d]", pc->id);

		/* Save this wsi in the proxy con structure as the client side, so that
		 * it can be looked up by callbacks made the game side wsi... */
		pc->client->wsi_client = wsi;

		lws_get_peer_simple(pc->client->wsi_client,buf,sizeof(buf));
		pc->client->hostname = strdup(buf);
		locid_info(pc,"Client From: '%s'", pc->client->hostname);

		/* grab a string copy of the peer's address */
		if(lws_hdr_copy(pc->client->wsi_client,buf,sizeof(buf),WSI_TOKEN_X_FORWARDED_FOR) > 0) {
			locid_info(pc,"Using x-forwarded-for as the hostname: '%s'", buf);
			if(pc->client->hostforwarder) free(pc->client->hostforwarder);
			pc->client->hostforwarder = pc->client->hostname;
			pc->client->hostname = strdup(buf);
		} else {
			if(pc->client->hostforwarder) free(pc->client->hostforwarder);
			pc->client->hostforwarder = strdup(pc->client->hostname);
		}

		if(lws_hdr_copy(pc->client->wsi_client,buf,sizeof(buf),WSI_TOKEN_HTTP_USER_AGENT) > 0) {
			locid_info(pc,"User Agent: '%s'", buf);
			if(pc->client->useragent) {
				g_free(pc->client->useragent);
			}
			pc->client->useragent = strdup(buf);
		}

		if(lws_hdr_copy(pc->client->wsi_client,buf,sizeof(buf),WSI_TOKEN_HTTP_REFERER) > 0) {
			/* could save referer in the client struct and pass it up to the
			 * game in an env var.. but for now just log it.  Actually, it
			 * shouldn't ever appear, because this is supposed to be a
			 * websocket connection that our own client initiated.  (so no
			 * referrer) */
			locid_info(pc,"Referer: '%s'", buf);
		}

		/* Don't open up the connection to the game until the client
		 * specifically requests it. This is so that the client has a chance to
		 * send up any environment parameters first */
		char *hello = get_proxy_name();
		loci_client_send_cmd(pc,HELLO,hello,strlen(hello));
		free(hello);

		/* arrange for a timer pulse for idle timeout and rate tracking. */
		lws_set_timer_usecs(wsi,IDLE_TIMER_USEC);

		break;

	case LWS_CALLBACK_WS_PEER_INITIATED_CLOSE:
		locid_debug(DEBUG_CLIENT,pc,"client initiated close");
		set_client_state(pc,PRXY_DOWN);
		break;

	case LWS_CALLBACK_CLOSED: {
		pc->client->wsi_client = NULL;
		lws_set_opaque_user_data(wsi, NULL);
		set_client_state(pc,PRXY_DOWN);

		char buf[1024];
		iostat_printhuman(buf,sizeof(buf),pc->client->ios);
		locid_info(pc,"client closed: %s",buf);

		/* if the game side has either not opened, or has closed and cleaned
		 * itself up, we can get rid of the proxy_conn too and be all done. */
		if (get_game_state(pc) <= PRXY_DOWN) {
			/* The game side of the proxy is already gone... */
			locid_debug(DEBUG_CLIENT,pc,"client side full close");
			empty_proxy_queue(pc->client->client_q); 
			set_client_state(pc,PRXY_INIT);
			/* locid_info(pc,"Proxy Session Ends.");
			free_proxy_conn(pc);*/
			loci_proxy_shutdown(pc);
			break;
		}

		/* The game side of the proxy is still alive... */
		locid_debug(DEBUG_CLIENT,pc,"client side half close");
		break;
	}

	case LWS_CALLBACK_SERVER_WRITEABLE:
		/* this callback happens every three seconds while client is open, no matter what. */

		if(get_game_state(pc) == PRXY_BLOCKING) {
			locid_debug(DEBUG_CLIENT,pc,"Game side is blocking on security check.");
			break;
		}

		if (!pc || g_queue_is_empty(pc->client->client_q))
			break;
		
		msg = g_queue_pop_head(pc->client->client_q);
		data = ((uint8_t *)&msg[1]) + LWS_PRE;

		/* notice we allowed for LWS_PRE in the payload already */
		m = lws_write(wsi, data, msg->len, LWS_WRITE_BINARY);  /* jsj should this be LWS_WRITE_BINARY? */
		a = (int)msg->len;
		free(msg);

		if (m < a) {
			locid_debug(DEBUG_LWS,pc,"ERROR %d writing to ws", m);
			return -1;
		}

		/* tweak the iostat counter. */
		iostat_incr(pc->client->ios,0,m);

		/* and repeat while the queue contains messages. */
		if (!(g_queue_is_empty(pc->client->client_q))) {
			lws_callback_on_writable(wsi);
		}
		break;

	case LWS_CALLBACK_RECEIVE:
		if (!pc) break;

		/* tweak the iostat counter. */
		iostat_incr(pc->client->ios,len,0);

		/* de-encapsulate inbound from the client here. The unfiltered data is
		 * at *in.  It needs its loci protocol framing translated, and then
		 * sent on to the outbound game q.*/
		loci_client_parse(pc,in,len);

		break;

	case LWS_CALLBACK_TIMER: {
		locid_debug(DEBUG_LWS,pc,"LWS_CALLBACK_TIMER");
		if(!pc) break;

		iostat_checkpoint(pc->client->ios,0.9);

		/* grab a copy of the current tcp info */
		int infolen = sizeof(struct tcp_info);
		getsockopt(
			lws_get_socket_fd(wsi),
			IPPROTO_TCP,TCP_INFO,
			&(pc->client->tcp_info),
			(socklen_t *)&infolen
		);

		if(global_debug_facility & DEBUG_CLIENT) {
			char buf[4096];
			iostat_printhrate(buf,sizeof(buf),pc->client->ios);
			locid_debug(DEBUG_CLIENT,pc,buf);
		}

		/* don't forget to reschedule. */
		lws_set_timer_usecs(wsi,IDLE_TIMER_USEC);

		/* and pet the doggie. */
		if(loci_proxy_watchdog(pc)) {
			loci_proxy_shutdown(pc);
		}

		break;
	}

	default:
		if(pc) {
			locid_debug(DEBUG_EVENTNO,pc,"event %d %s not handled",reason,locid_lws_decode(reason));
		}
		break;
	}

	return 0;
}

/* parse verbose json data send from the web client.  */
int loci_client_json_cmd_parse(proxy_conn_t *pc,char *str, size_t len) {
	return(0);
}



/* msg is just ignored for now. Could be a subcommand later*/
void loci_client_game_list(proxy_conn_t *pc, char *msg) {

	json_object *jobj;
	json_object *request;
	char *jstr;

	/* extract the request */
	if(!(request = json_tokener_parse(msg))) {
		locid_debug(DEBUG_CLIENT,pc,"%s Bad game_list request %s", pc->client->hostname,msg);
		return;
	}
	char *searchstr = json_object_get_string(json_object_object_get(request,"search"));

	/* fulfill the request */
	jobj = game_db_get_server_list(searchstr);

	/* ship out the answer */
	jstr = json_object_to_json_string(jobj);

	loci_client_send_cmd(pc,GAME_LIST,jstr,strlen(jstr));
	json_object_put(jobj);

	return;
}

/* msg is a jobj string of host/port/ssl. */
void loci_client_more_info(proxy_conn_t *pc, char *msg) {

	json_object *request;

	if(!(request = json_tokener_parse(msg))) {
		locid_debug(DEBUG_CLIENT,pc,"%s Bad more_info request %s", pc->client->hostname,msg);
		return;
	}

	char *endpoint = json_object_get_string(json_object_object_get(request,"endpoint"));
	char *host = json_object_get_string(json_object_object_get(request,"host"));
	int port = json_object_get_int(json_object_object_get(request,"port"));
	int ssl = json_object_get_boolean(json_object_object_get(request,"ssl"));

	endpoint_req_t *req = loci_endpoint_from_url(pc,endpoint);
	json_object *jobj = game_db_endpoint_lookup(req);
	free_endpoint_req(req);
	
	if(!jobj) {
		jobj=json_object_new_object();
	} else {
		/* don't leak the internal db indexes to the client. */
		json_object_object_del(jobj,"id");
		json_object_object_del(jobj,"epid");
	}

	char *jstr = json_object_to_json_string(jobj);
	locid_debug(DEBUG_DB,pc,"more_info: %s",jstr);

	loci_client_send_cmd(pc,MORE_INFO,jstr,strlen(jstr));
	json_object_put(jobj);

	return;
}

/* msg is a jobj string of host/port/ssl. */
void loci_client_afk(proxy_conn_t *pc, char *msg) {

	json_object *request;

	locid_debug(DEBUG_CLIENT,pc,"AFK %s",msg);

	if(!(request = json_tokener_parse(msg))) {
		locid_debug(DEBUG_CLIENT,pc,"%s Bad status %s", pc->client->hostname,msg);
		return;
	}

	char *visibilityState = json_object_get_string(
		json_object_object_get(request,"visibilityState")
	);

	if(!strcmp(visibilityState,"hidden")) {
		set_client_afk(pc,1);
	} else {
		set_client_afk(pc,0);
	}
	
	json_object_put(request);

	return;
}
