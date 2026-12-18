/* game.c - LociTerm game side protocols */
/* Created: Sun May  1 10:42:59 PM EDT 2022 malakai */
/* $Id: game.c,v 1.11 2024/12/06 04:59:51 malakai Exp $*/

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
#include <string.h>
#include <signal.h>
#include <glib.h>
#include <json-c/json.h>

#include "libtelnet.h"

#include "debug.h"
#include "proxy.h"
#include "connect.h"
#include "telnet.h"
#include "gamedb.h"
#include "iostats.h"
#include "scan.h"
#include "endpoint.h"
#include "gmcp.h"

#include "game.h"

/* structures and types */

/* local function declarations */

/* locals */

/* functions */
void loci_game_update_telopts(proxy_conn_t *pc);
void loci_game_update_gmcp_supports(proxy_conn_t *pc);
int game_db_clear_gmcp_supports(proxy_conn_t *pc, int gameid);
int game_db_update_gmcp_support(proxy_conn_t *pc, int gameid, const char *module);

game_conn_t *new_game_conn(void) {
	game_conn_t *n;

	n = (game_conn_t *)malloc(sizeof(game_conn_t));
	/* lws example code always does this to its embedded struct lws's. Doesn't
	 * hurt to do it to the whole game_conn_t.*/
	memset(n, 0, sizeof(*n));  

	n->wsi_game = NULL;
	n->game_q = g_queue_new();
	n->game_state = PRXY_INIT;
	n->game_telnet = NULL;
	n->uuid = g_uuid_string_random();
	n->ttype_state = 0;
	n->endpoint = NULL;

	n->ios = iostat_new();

	n->check_wait = 0;
	n->check_protocol = 0;
	n->request_mssp = 0;
	n->data_sent = 0;
	n->reconnections = 0;

	n->gmcp_supports = NULL;

	return(n);
}

void free_game_conn(game_conn_t *f) {

	if(f->wsi_game) {
		lws_set_opaque_user_data(f->wsi_game, NULL);
		lws_wsi_close(f->wsi_game, LWS_TO_KILL_SYNC);
		f->wsi_game = NULL;
	}

	if(f->game_q) {
		empty_proxy_queue(f->game_q);
		g_queue_free(f->game_q);
		f->game_q = NULL;
	}

	if(f->game_telnet) {
		telnet_free(f->game_telnet);
		f->game_telnet = NULL;
	}

	if(f->endpoint) {
		free_endpoint_req(f->endpoint);
		f->endpoint = NULL;
	}

	if(f->uuid) g_free(f->uuid);
	f->uuid = NULL;

	if(f->ios) iostat_free(f->ios);
	f->ios = NULL;

	if(f->gmcp_supports) {
		g_list_free_full(
			g_steal_pointer(&(f->gmcp_supports)),
			g_free
		);
	}

	f->pc = NULL;
	free(f);
}


void loci_game_write(proxy_conn_t *pc, char *in, size_t len) {
	proxy_msg_t *msg;
	uint8_t *data;

	/* notice we over-allocate by LWS_PRE + rx len */
	msg = (proxy_msg_t *)malloc(sizeof(*msg) + LWS_PRE + sizeof(char) + len);
	data = (uint8_t *)&msg[1] + LWS_PRE;
	memset(msg, 0, sizeof(*msg));
	msg->len = len;
	/* The rest is the message. */
	/* INSERT TELNET PARSER HERE */
	memcpy(data,in,len);
	/* put it on the game q and request service. */
	g_queue_push_tail(pc->game->game_q,msg);
	if(pc->game->wsi_game) {
		lws_callback_on_writable(pc->game->wsi_game);
	}
	return;
}
	

int loci_game_parse(proxy_conn_t *pc, char *in, size_t len) {
	if(pc->game->game_telnet) {
		telnet_recv(pc->game->game_telnet,in,len);
	}
	return(1);
}


/* did the other side agree to the telopt protocol? */
int loci_game_telopt_active(proxy_conn_t *pc,uint8_t telopt) {

	game_conn_t *gc;

	if(!pc) return(0);
	if(!(gc=pc->game)) return(0);
	if(!(gc->game_telnet)) return(0);
	
	int them = 0;
	int us = 0;
	telnet_check_option(gc->game_telnet,telopt,&us,&them);
	if((us == 1) || (them == 1)) {
		return(1);
	}
	return(0);
	
}

void loci_game_update_telopts(proxy_conn_t *pc) {

	game_conn_t *gc = pc->game;
	int us,them;
	int count=0;

	if(config->db_inuse != 1) { 
		return;
	}
	
	int id = json_object_get_int(json_object_object_get(pc->game_db_entry,"id"));
	game_db_clear_telopts(pc,id);

	int *inq = telnet_option_list(gc->game_telnet);
	for(int i=0;inq[i]!=-1;i++) {
		int telopt = inq[i];
		if (telnet_check_option(gc->game_telnet,telopt,&us,&them)) {
			locid_debug(DEBUG_TELNET,pc,
				"'%s' us=%d them=%d\n",
				telopt_name(telopt),
				us,them
			);
			game_db_update_telopt(pc,id,telopt,us,them);
		}
		count++;
	}
	if(count == 0) {
		locid_debug(DEBUG_TELNET,pc,"Game spoke NO telnet.");
	}
	free(inq);
}

/* lws callback for game side of the proxy. Works for both RAW tcp mode and WebSocket mode. */
int callback_loci_game(struct lws *wsi, enum lws_callback_reasons reason,
			  void *user, void *in, size_t len)
{
	proxy_conn_t *pc;
	proxy_msg_t *msg;
	uint8_t *data;
	int m, a;

	if(reason == LWS_CALLBACK_USER) {
		/* pc is passed in via the user pointer */
		pc = user;
	} else {
		/* pc is stored in the wsi user data area.  fetch it.  (pc may come back
		 * NULL on the first time this is called, but that's ok.)*/
		pc = (proxy_conn_t *)lws_get_opaque_user_data(wsi);
	}

	locid_debug(DEBUG_EVENTNO,pc,"event %d %s",reason,locid_lws_decode(reason));

	/* any event triggers a timeout check. */
	if(pc && (get_game_state(pc) == PRXY_BLOCKING) ) {
		security_enforcement(pc);
	}

	/* some special handling for proxy forced close or reconnect message when
	 * the game side wsi is already active.  */
	if( (reason == LWS_CALLBACK_RAW_WRITEABLE) ||
		(reason == LWS_CALLBACK_CLIENT_WRITEABLE) ) {
		if( (pc->game->game_state == PRXY_CLOSING) ||
			(pc->game->game_state == PRXY_RECONNECTING)
		) {
			locid_debug(DEBUG_GAME,pc,"force game side to close.");
			reason = LWS_CALLBACK_RAW_CLOSE;
		}
	}

	switch (reason) {
	case LWS_CALLBACK_USER:
	case LWS_CALLBACK_CLIENT_CONNECTION_ERROR:
		locid_debug(DEBUG_LWS,pc,"LWS_CALLBACK_CLIENT_CONNECTION_ERROR.");

		locid_info(pc,"Game LWS connection error, %s",
			(in)?in:"(No error message)"
		);

		if(game_db_get_epstatus(pc) == DBSTATUS_NOT_CHECKED) {
			game_db_update_status(pc,DBSTATUS_NO_ANSWER);
		}
		scanner_update_status(pc,DBSTATUS_NO_ANSWER);
		pc->game->wsi_game = NULL;
		set_game_state(pc,PRXY_INIT);
		loci_proxy_shutdown(pc);
		break;

	case LWS_CALLBACK_CONNECTING:
		locid_debug(DEBUG_LWS,pc,"LWS_CALLBACK_CONNECTING");
		set_game_state(pc,PRXY_CONNECTING);
		pc->game->data_sent = 0;
		/* set up a timeout for connecting.  If connection is still in
		 * PRXY_CONNECTING after this timer fires, the timer handler will kill
		 * the connection attempt. */
		lws_set_timer_usecs(wsi,CONNECTING_TIMEOUT_USEC);
		break;

	case LWS_CALLBACK_WSI_CREATE:
		/* happens after LWS_CALLBACK_CONNECTING */
		locid_debug(DEBUG_LWS,pc,"LWS_CALLBACK_WSI_CREATE");
		//set_game_state(pc,PRXY_DOWN);
		//pc->game->wsi_game = wsi;
		//lws_callback_on_writable(wsi);
		break;

	case LWS_CALLBACK_RAW_ADOPT:
		/* Not really sure when or if this happens. */
		locid_debug(DEBUG_LWS,pc,"LWS_CALLBACK_RAW_ADOPT");
		// set_game_state(pc,PRXY_DOWN);
		// pc->game->wsi_game = wsi;
		// lws_callback_on_writable(wsi);
		break;

	case LWS_CALLBACK_CLIENT_APPEND_HANDSHAKE_HEADER: {
		/* callback happens if connection type is websocket.  Proxy any
		 * appropriate headers here. */

		unsigned char **p = (unsigned char **)in;
		unsigned char *end = (*p) + len;
		char *val;
		int res=0;

		if((val = loci_client_get_hostforwarder(pc))) {
			if( !lws_add_http_header_by_token(
					wsi, WSI_TOKEN_X_FORWARDED_FOR,
					(const unsigned char*)val,strlen(val),
					p,end
				)
			) {
				locid_debug(DEBUG_GAME,pc,"append forwarded_for '%s'",val);
			} else {
				locid_debug(DEBUG_GAME,pc,"unable to append forwarded_for");
			}

		}

		if((val = loci_client_get_useragent(pc))) {
			if( !lws_add_http_header_by_token(
					wsi, WSI_TOKEN_HTTP_USER_AGENT,
					(const unsigned char*)val,strlen(val),
					p,end
				)
			) {
				locid_debug(DEBUG_GAME,pc,"append user_agent '%s'",val);
			} else {
				locid_debug(DEBUG_GAME,pc,"unable to append user_agent");
			}
		}

		break;
	}
	
	case LWS_CALLBACK_CLIENT_FILTER_PRE_ESTABLISH: {
		/* last time to get at the headers, per lws docs. */
		
		const struct lws_protocols* p = lws_get_protocol(wsi);
		locid_debug(DEBUG_GAME,pc,"Local Protocol is %s",p->name);

		char val[1024];
		int len = lws_hdr_copy(wsi,val,sizeof(val),WSI_TOKEN_PROTOCOL);
		if(len != -1) {
			locid_debug(DEBUG_GAME,pc,"Game chose Sec-WebSocket-Protocol '%s'",val);
		} else {
			locid_debug(DEBUG_GAME,pc,"Game did not chose a Sec-WebSocket-Protocol");
			*val = '\0';
		}

		/* if validation is enabled, check that the upgraded protocol is one of
		 * the ones we offered. */
		if(config->game_sws_validate && strcmp(config->game_sws_protocol,"")) {
			gchar **allowed = g_strsplit(config->game_sws_protocol,",",-1);
			gboolean validated = g_strv_contains((const gchar**) allowed,val);
			g_strfreev(allowed);
			if(!validated) {
				locid_debug(DEBUG_GAME,pc,"Could not find '%s' in configured protocls '%s'.",
					val,
					config->game_sws_protocol
				);
				locid_info(pc,"Game Sec-WebSocket-Protocol validation failed.");
				/* close the connection. */
				return(-1);
			}

		}
		break;
	}

	case LWS_CALLBACK_RAW_CONNECTED:
	case LWS_CALLBACK_CLIENT_ESTABLISHED:
		locid_debug(DEBUG_LWS,pc,"LWS_CALLBACK_RAW_CONNECTED");


		locid_info(pc,"Game side connected.");

		const struct lws_protocols* p = lws_get_protocol(wsi);
		locid_info(pc,"Selected Protocol is %s",p->name);


		/* update last connection if this isn't a locibot run. */
		if(!(pc->scanner)) {
			game_db_update_lastconnection(pc);
		}
		loci_telnet_init(pc->game);
		if(pc->game->check_protocol || pc->game->check_wait) {
			locid_info(pc,"Blocking for protocol check.");
			set_game_state(pc,PRXY_BLOCKING);
		} else {
			locid_info(pc,"No protocol check required.");
			/* We're connected, no more security checks, so mark approved. */
			if( (game_db_get_epstatus(pc) == DBSTATUS_NOT_CHECKED) ||
				(game_db_get_epstatus(pc) == DBSTATUS_NO_ANSWER)
			) {
				game_db_update_status(pc,DBSTATUS_APPROVED);
			}
			scanner_update_status(pc,DBSTATUS_APPROVED);
			set_game_state(pc,PRXY_UP);
			loci_client_send_key(pc);
			loci_client_send_echosga(pc);
		}
		/* arrange for a timer pulse for idle timeout and rate tracking. */
		lws_set_timer_usecs(wsi,IDLE_TIMER_USEC);
		break;

	case LWS_CALLBACK_CLIENT_CLOSED:
	case LWS_CALLBACK_RAW_CLOSE: {
		if(!pc) return(-1);
		locid_debug(DEBUG_LWS,pc,"LWS_CALLBACK_RAW_CLOSE\n");

		/* save all of the telnet options that were seen. */
		if(pc->game && pc->game->request_mssp) {
			loci_game_update_telopts(pc);
		}

		/* save all of the gmcp supports that were seen. */
		if(pc->game && pc->game->gmcp_supports) {
			loci_game_update_gmcp_supports(pc);
		}

		/* log the iostats. */
		char buf[1024];
		iostat_printhuman(buf,sizeof(buf),pc->game->ios);
		locid_info(pc,"game closed: %s",buf);

		/* log compression ratios */
		if(pc->game->game_telnet) {
			mccpx_stream_t *st = telnet_mccpx_getstream(pc->game->game_telnet,STREAM_SEND);
			if(st->out > 0) {
				iostat_printratio(buf,sizeof(buf),st->in,st->out);
				locid_info(pc,"Compression ratio %s: %s",
					(st->requested)?st->requested:"",
					buf
				);
				locid_info(pc,"Compression runtime %s: %f μs",
					(st->requested)?st->requested:"",
					(double)st->runtime.tv_sec + ((double)st->runtime.tv_nsec / 1e9) * 1e6
				);
			}
		}

		if(pc->game->game_telnet) {
			mccpx_stream_t *st = telnet_mccpx_getstream(pc->game->game_telnet,STREAM_RECV);
			if(st->in > 0) {
				iostat_printratio(buf,sizeof(buf),st->out,st->in);
				locid_info(pc,"Decompression ratio %s: %s",
					(st->requested)?st->requested:"",
					buf
				);
				locid_info(pc,"Decompression runtime %s: %f μs",
					(st->requested)?st->requested:"",
					(double)st->runtime.tv_sec + ((double)st->runtime.tv_nsec / 1e9) * 1e6
				);
			}
		}

		/*
		 * Clean up any pending messages to us that are never going
		 * to get delivered now, we are in the middle of closing
		 */
		empty_proxy_queue(pc->game->game_q);

		/*
		 * Remove our pointer from the proxy_conn... we are about to
		 * be destroyed.
		 */
		pc->game->wsi_game = NULL;
		lws_set_opaque_user_data(wsi, NULL);

		/* does this signal the end of both sides of the proxy? */
		if (get_client_state(pc) <= PRXY_DOWN) {
			/*
			 * The original ws conn is already closed... then we are
			 * the last guy still holding on to the proxy_conn...
			 * and we're going away, so let's destroy it
			 */
			/* locid_info(pc,"Proxy Session Ends.");
			free_proxy_conn(pc); */
			loci_proxy_shutdown(pc);
			break;
		}

		if( (get_game_state(pc) == PRXY_BLOCKING) &&
			(
				(game_db_get_epstatus(pc) == DBSTATUS_NOT_CHECKED) ||
				(game_db_get_epstatus(pc) == DBSTATUS_NO_ANSWER)
			)
		) {
			/* a security check was in process, but the connection has closed
			 * without passing.*/
			game_db_update_status(pc,DBSTATUS_BAD_PROTOCOL);
			scanner_update_status(pc,DBSTATUS_BAD_PROTOCOL);
			locid_info(pc,"game didn't meet protocol requirements.");
		}

		if( (get_game_state(pc) == PRXY_RECONNECTING) ) {

			free_game_conn(pc->game);
			pc->game = new_game_conn();
			pc->game->pc = pc;
			return(loci_connect_requested_game(pc));

		} else {
			set_game_state(pc,PRXY_DOWN);
			locid_debug(DEBUG_GAME,pc,"game side down, shutting down client side.");
			/* Trigger client side close. */
			loci_client_shutdown(pc);
		} 

		break;
	}

	case LWS_CALLBACK_CLIENT_RECEIVE:
		locid_debug(DEBUG_LWS,pc,"LWS_CALLBACK_CLIENT_RECEIVE (%s frame)",
			lws_frame_is_binary(wsi)?"binary":"text"
		);
		/* fallthrough, NO break; */
	case LWS_CALLBACK_RAW_RX:
		locid_debug(DEBUG_LWS,pc,"LWS_CALLBACK_RAW_RX (%d)", (int)len);

		if (!pc)
			break;

		iostat_incr(pc->game->ios,len,0);
		
		if(get_game_state(pc) != PRXY_CLOSING) {
			loci_game_parse(pc,in,len);
		}
		if(get_game_state(pc) == PRXY_BLOCKING) {
			if( pc->game->check_protocol == 0 ) {
				/* all of the checks are cleared. */
				pc->game->check_wait = 0;
				locid_debug(DEBUG_TELNET,pc,"All protocol checks PASSED, unblocking.");
				game_db_update_status(pc,DBSTATUS_APPROVED);
				scanner_update_status(pc,DBSTATUS_APPROVED);
				locid_info(pc,"game passed protocol requirements.");
				set_game_state(pc,PRXY_UP);
				loci_client_send_key(pc);
			}
		}
	
		break;

	case LWS_CALLBACK_CLIENT_WRITEABLE:
	case LWS_CALLBACK_RAW_WRITEABLE:
		locid_debug(DEBUG_LWS,pc,"LWS_CALLBACK_RAW_WRITEABLE");
		if (!pc || g_queue_is_empty(pc->game->game_q))
			break;

		msg = g_queue_pop_head(pc->game->game_q);
		data = (uint8_t *)&msg[1] + LWS_PRE;

		/* notice we allowed for LWS_PRE in the payload already */
		m = lws_write(wsi, data, msg->len, LWS_WRITE_BINARY); 
		a = (int)msg->len;
		free(msg);

		if (m < a) {
			locid_debug(DEBUG_LWS,pc,"ERROR %d writing to raw", m);
			return -1;
		}

		iostat_incr(pc->game->ios,0,m);

		/*
		 * If more to do...
		 */
		if (!(g_queue_is_empty(pc->game->game_q))) {
			lws_callback_on_writable(wsi);
		}
		break;

	case LWS_CALLBACK_TIMER: {
		locid_debug(DEBUG_LWS,pc,"LWS_CALLBACK_TIMER");
		if(!pc) break;

		if( get_game_state(pc) == PRXY_CONNECTING ) {
			locid_debug(DEBUG_GAME,pc,"Connection timeout!");
			return(-1);
		}

		iostat_checkpoint(pc->game->ios,0.9);

		/* grab a copy of the current tcp info */
		int infolen = sizeof(struct tcp_info);
		getsockopt(
			lws_get_socket_fd(wsi),
			IPPROTO_TCP,TCP_INFO,
			&(pc->game->tcp_info),
			(socklen_t *)&infolen
		);

		if(global_debug_facility & DEBUG_GAME) {
			char buf[4096];
			iostat_printhrate(buf,sizeof(buf),pc->game->ios);
			locid_debug(DEBUG_GAME,pc,buf);
		}

		/* don't forget to reschedule. */
		lws_set_timer_usecs(wsi,IDLE_TIMER_USEC);

		/* and pet the doggie. */
		if(loci_proxy_watchdog(pc)) {
			loci_proxy_shutdown(pc);
		}

		/* but... if this was a scanner initiated connection, close it down. */
		if(pc->scanner) {
			loci_proxy_shutdown(pc);
		}

		break;
	}

	default:
		locid_debug(DEBUG_EVENTNO,pc,"event %d %s not handled",reason,locid_lws_decode(reason));
		break;
	}

	return 0;
}

void loci_game_set_gmcp_supports_list(proxy_conn_t *pc,const char *buffer, size_t size) {

	json_object *gmcp = loci_gmcp_parse(pc,buffer,size);

	/* the module was already determined to be "Core.Supports.Set" by the caller. */

	json_object *data = json_object_object_get(gmcp,"data");

	if(!json_object_is_type(data,json_type_array)) {
		locid_debug(DEBUG_GMCP,pc,"Malformed supports set array?");
	} else {
		for(int i=0;i<json_object_array_length(data);i++) {
			locid_debug(DEBUG_GMCP,pc,"Server gmcp supports: '%s'",
				json_object_get_string(json_object_array_get_idx(data,i))
			);
			pc->game->gmcp_supports = g_list_append(
				pc->game->gmcp_supports,
				g_strdup( 
					json_object_get_string(json_object_array_get_idx(data,i))
				)
			);
		}
	}

	json_object_put(gmcp);
}

int game_db_clear_gmcp_supports(proxy_conn_t *pc, int gameid) {
	
	char *sqlstr;
	int ret;

	sqlstr = sqlite3_mprintf(
		"DELETE FROM SUPPORTS WHERE "
			"GAME is %d "
		";",
		gameid
	);
	ret = game_db_exec(pc,sqlstr);
	sqlite3_free(sqlstr);
	return(ret);
}

int game_db_update_gmcp_support(proxy_conn_t *pc, int gameid, const char *module) {
	char *sqlstr;
	int ret;

	gchar *downcased = g_ascii_strdown(module,-1);

	sqlstr = sqlite3_mprintf(
		"INSERT INTO SUPPORTS "
			"(GAME,MODULE) "
			"VALUES (%d,%Q) "
		";",
		gameid,
		downcased
	);
	ret = game_db_exec(pc,sqlstr);
	sqlite3_free(sqlstr);

	g_free(downcased);
	return(ret);

}

void loci_game_update_gmcp_supports(proxy_conn_t *pc) {

	if(config->db_inuse != 1) { 
		return;
	}
	int id = json_object_get_int(json_object_object_get(pc->game_db_entry,"id"));

	game_db_clear_gmcp_supports(pc,id);
	
	GList *sups = pc->game->gmcp_supports;
	/* ultimately update the database. */
	for(GList *i = sups;i;i=i->next) {
		locid_debug(DEBUG_GMCP,pc,"%s",
			i->data
		);
		game_db_update_gmcp_support(pc,id,i->data);
	}
}
