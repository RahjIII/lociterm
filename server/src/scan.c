/* scan.c - locibot game scanner and crawler */
/* Created: Sat Jan 25 01:55:54 PM EST 2025 malakai */
/* Copyright © 2025-2026 Jeffrika Heavy Industries */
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

#include <libwebsockets.h>
#include <string.h>
#include <signal.h>
#include <glib.h>
#include <uv.h>
#include <sqlite3.h>

#include "debug.h"
#include "proxy.h"
#include "connect.h"
#include "gamedb.h"
#include "client.h"
#include "gmcp.h"

#include "scan.h"

/* local #defines */
#ifndef ARRAY_SIZE
#define ARRAY_SIZE(array) (sizeof(array) / sizeof(array[0]))
#endif

/* structs and typedefs */

/* local variable declarations */
static uv_timer_t scan_main_timer;
static uv_timer_t scan_batch_timer;

static uint64_t scan_interval = 60*60*1000;		/* 1hr in ms */
static uint64_t scan_batch_delay = 30*1000;	/* in ms */
static uint64_t scan_batch_size = 3;			/* three */
static uint64_t scan_older_than_s = 60*60;		/* 1hr in seconds */
static uint64_t scan_down_after_s = 60*60*24*7;		/* 1wk in seconds */

/* local function declarations */
void scanner_init(uv_loop_t *uvloop,struct locid_conf *config);
void scanner_main(uv_timer_t *handle);
struct scan_tbd_entry *new_scan_tbd_entry(void);
void free_scan_tbd_entry(struct scan_tbd_entry *f);
void scanner_dispatch(struct scan_tbd_entry *tbde);
GList *scanner_get_tbd(char *sqlstr);
GList *scanner_enabled_list(void);
GList *scanner_forced_list(void);
GList *scanner_single_game_list(int id);
void add_endpoints_to_tbde(struct scan_tbd_entry *tbde,void *data);
GList *get_endpoint_url_list(int gameid);

void loci_scanner_mock_gmcp_hello(proxy_conn_t *pc);
void loci_scanner_mock_gmcp_supports(proxy_conn_t *pc);

/* ---- code starts here. ---- */
struct scan_tbd_entry *new_scan_tbd_entry(void) {
	struct scan_tbd_entry *new;
	new = (struct scan_tbd_entry *)malloc(sizeof(struct scan_tbd_entry));
	new->laststatus = 0;
	new->status = 0;
	new->endpoints = NULL;
	/* initial size is just a guess, it'll grow as needed */
	new->greeting = g_string_sized_new(8192);
	return(new);
}

void free_scan_tbd_entry(struct scan_tbd_entry *f) {
	if(!f) return;
	if(f->greeting) {
		g_string_free(f->greeting,TRUE);
		f->greeting = NULL;
	}
	if(f->endpoints) {
		g_list_free_full(g_steal_pointer (&(f->endpoints)) ,g_free);
		f->endpoints = NULL;
	}

	free(f);
}

/* called to set up the scanner events. */
void scanner_init(uv_loop_t *uvloop,struct locid_conf *config) {

	if( (config->scan_enabled == 0) ) {
		locid_debug(DEBUG_SCAN,NULL,"Config [scan]->enabled is false.");
		return;
	}

	if (config->db_inuse != 1) {
		locid_debug(DEBUG_SCAN,NULL,"Config [scan]->enabled is true, but there is no DB in use.");
		return;
	}

	scan_interval = (config->scan_check_interval * 60*1000); /* minutes to ms */
	scan_older_than_s = config->scan_expired * 60 * 60; /* hours to seconds */
	scan_down_after_s = config->scan_down * 60 * 60; /* hours to seconds */
	scan_batch_size = config->scan_batch_size;  /* Same units */
	scan_batch_delay = config->scan_batch_delay * 1000; /* seconds to ms */

	locid_debug(DEBUG_SCAN,NULL,"interval=%d->%d, older_than_s=%d->%d, batch_delay=%d->%d",
		config->scan_check_interval, scan_interval,
		config->scan_expired, scan_older_than_s,
		config->scan_batch_delay, scan_batch_delay
	);

	/* init the batch loop timer, but don't start it yet.*/
	uv_timer_init(uvloop,&scan_batch_timer);

	/* init the main loop timer, and start it up one second from now.*/
	uv_timer_init(uvloop,&scan_main_timer);
	uv_timer_start(&scan_main_timer, scanner_main, 1000, scan_interval);

	locid_log("Scanner Enabled.");
}

/* Called by uv_timers to handle creation and dispatching of scan requests. */
void scanner_main(uv_timer_t *handle) {

	static GList *tbd = NULL;
	struct scan_tbd_entry *tbde;
	static int runcount = 0;

	if(tbd == NULL) {
		if(config->scan_forced) {
			if(runcount == 0) {
				locid_log("Running in Forced scan mode, will exit upon completion.");
				if(config->scan_fix_id > -1) {
					tbd = scanner_single_game_list(config->scan_fix_id);
				} else {
					tbd = scanner_forced_list();
				}
			}
		} else {
			tbd = scanner_enabled_list();
		}
		if(g_list_length(tbd) != 0) {
			locid_log("Scanner found %d games to refresh.",g_list_length(tbd));
		}
		runcount++;
	}

	/* dispatch some of the hosts on the tbd list. */
	for(int i=0;tbd && i<scan_batch_size;i++) {
		tbde = tbd->data;
		tbd = g_list_remove(tbd,tbde);
		/* the tbde gets free'd from scanner_finalize.*/
		/* dispatch it! */
		scanner_dispatch(tbde);
	}

	if(tbd) {
		/* If there is more to do, call again in a short interval. */
		uv_timer_start(&scan_batch_timer, scanner_main, scan_batch_delay,0);
		locid_debug(DEBUG_SCAN,NULL,"%d more to do, dispatch in %d ms",
			g_list_length(tbd), scan_batch_delay
		);
	} else {
		if(config->scan_forced) {
			int waiting_on = get_active_scan_count();
			if(waiting_on > 0) {
				/* give 'em some more time to complete. */
				uv_timer_start(&scan_batch_timer, scanner_main, scan_batch_delay,0);
				locid_debug(DEBUG_SCAN,NULL,"Waiting for %d scans to complete.",
					waiting_on
				);
			} else {
				/* We're done, shut 'er down! */
				locid_log("Forced scan completed, exiting.");
				locid_stop();
			}
		} else {
			locid_debug(DEBUG_SCAN,NULL,"Scanner dispatch complete.");
		}
	}
	uv_timer_again(handle);

	return;
}


/* returns a GList of games to be scanned automatically when scanner is enabled. */
GList *scanner_enabled_list(void) {

	char *sqlstr;

	sqlstr = sqlite3_mprintf(
		"SELECT G.ID, S.STATUS "
			"FROM GAMEDB AS G "
		"LEFT JOIN SCAN AS S ON S.GAME = G.ID "
		"WHERE "
		"(G.STATUS IN (%d,%d)) AND "
		"(unixepoch(CURRENT_TIMESTAMP) - unixepoch(coalesce(S.LASTSCAN,0)) >= %d) AND "
		"NOT ((coalesce(S.STATUS,%d) IS %d) AND (unixepoch(CURRENT_TIMESTAMP) - unixepoch(coalesce(S.SINCE,CURRENT_TIMESTAMP)) >= %d)) "
		"ORDER BY S.LASTSCAN"
		";",
		DBSTATUS_APPROVED,
		DBSTATUS_NO_ANSWER,
		scan_older_than_s,
		DBSTATUS_NOT_CHECKED,
		DBSTATUS_NO_ANSWER,
		scan_down_after_s
	);

	GList *tbd = scanner_get_tbd(sqlstr);
	g_list_foreach(tbd,(GFunc)add_endpoints_to_tbde,NULL);
	return(tbd);
}

/* returns a GList of games to be scanned when the force-scan option is enabled. */
GList *scanner_forced_list(void) {

	char *sqlstr;

	sqlstr = sqlite3_mprintf(
		"SELECT G.ID, S.STATUS "
			"FROM GAMEDB AS G "
		"LEFT JOIN SCAN AS S ON S.GAME = G.ID "
		"WHERE "
		"(G.STATUS IN (%d,%d)) AND "
		"(coalesce(S.STATUS,%d) IN (%d,%d)) "
		"ORDER BY S.LASTSCAN"
		";",
		DBSTATUS_APPROVED,
		DBSTATUS_NO_ANSWER,
		DBSTATUS_NO_ANSWER,
		DBSTATUS_NO_ANSWER,
		DBSTATUS_NOT_CHECKED
	);

	GList *tbd = scanner_get_tbd(sqlstr);
	g_list_foreach(tbd,(GFunc)add_endpoints_to_tbde,NULL);
	return(tbd);
}

/* returns a GList of a single game to be scanned, given its id. */
GList *scanner_single_game_list(int id) {

	char *sqlstr;
	sqlstr = sqlite3_mprintf(
		"SELECT "
		" G.ID, S.STATUS "
		"FROM GAMEDB AS G "
		"LEFT JOIN SCAN AS S ON S.GAME = G.ID "
		"WHERE "
		"(G.ID == %d) "
		";",
		id
	);

	GList *tbd = scanner_get_tbd(sqlstr);
	g_list_foreach(tbd,(GFunc)add_endpoints_to_tbde,NULL);
	return(tbd);
}

/* generic 'get my scan list from a sql string' function. */
GList *scanner_get_tbd(char *matching) {

	GList *tbd = NULL;
	sqlite3 *db;
	sqlite3_stmt *stmt;
	struct scan_tbd_entry *tbde;
	char *sqlstr;

	if(!config->db_inuse) { 
		return(NULL);
	}

	if ( (sqlite3_open(config->db_location, &db) != SQLITE_OK) ) {
		locid_debug(DEBUG_DB,NULL,"Ooops.  %s",sqlite3_errmsg(db));
		return(NULL); 
	}

	/* matching has to look something like this.
	sqlstr = sqlite3_mprintf(
		"SELECT "
		" G.ID, S.STATUS "
		"FROM GAMEDB AS G "
		"LEFT JOIN SCAN AS S ON S.GAME = G.ID "
		";"
	);
	*/

	/* first pass, get a list of all the gameids to be scanned. */
	if ( (sqlite3_prepare(db,matching,-1,&stmt,NULL) == SQLITE_OK) ){
		while (sqlite3_step(stmt) == SQLITE_ROW) {
			tbde = new_scan_tbd_entry();
			tbde->id = sqlite3_column_int(stmt,0);
			tbde->status = sqlite3_column_int(stmt,1);
			tbde->laststatus = tbde->status;
			tbd = g_list_append(tbd,tbde);
		}
		sqlite3_finalize(stmt);
	} else {
		locid_debug(DEBUG_DB,NULL,"Ooops.  %s",sqlite3_errmsg(db));
		return(NULL); 
	}


	sqlite3_close(db);
	return(tbd);
}

/* get a list of endpoints and concact them into the tbd entry's enpoints
 * list.*/
void add_endpoints_to_tbde(struct scan_tbd_entry *tbde,void *data) {

	GList *epl = get_endpoint_url_list(tbde->id);
	tbde->endpoints = g_list_concat(tbde->endpoints,epl);

}

/* return glist of endpoint urls for a given gameid. */
GList *get_endpoint_url_list(int gameid) {

	char *sqlstr = NULL;
	sqlite3 *db = NULL;
	sqlite3_stmt *stmt = NULL;
	GList *epl = NULL;

	if ( (sqlite3_open(config->db_location, &db) != SQLITE_OK) ) {
		locid_debug(DEBUG_DB,NULL,"Ooops.  %s",sqlite3_errmsg(db));
		return(NULL); 
	}

	/* second pass, add an ordered list of endpoints to each game. */
	sqlstr = sqlite3_mprintf(
		"SELECT URL "
		"FROM LOCATORS WHERE GAME IS %d "
		"AND STATUS IN (%d,%d,%d) "
		"ORDER BY PRIORITY DESC "
		";",
		gameid,
		DBSTATUS_APPROVED,
		DBSTATUS_NOT_CHECKED,
		DBSTATUS_NO_ANSWER
	);

	if ( (sqlite3_prepare(db,sqlstr,-1,&stmt,NULL) != SQLITE_OK) ){
		locid_debug(DEBUG_DB,NULL,"Ooops.  %s",sqlite3_errmsg(db));
		sqlite3_free(sqlstr);
		sqlite3_close(db);
		return(epl);
	}

	while (sqlite3_step(stmt) != SQLITE_DONE) {
		epl = g_list_append(epl,
			g_strdup((const char*)sqlite3_column_text(stmt, 0))
		);
	}
	sqlite3_free(sqlstr);
	sqlite3_finalize(stmt);
	sqlite3_close(db);
	return(epl);
}


/* creates a client-less proxy connection to a game. */
void scanner_dispatch(struct scan_tbd_entry *tbde) {

	proxy_conn_t *pc=0;

	if(!tbde) return;
	if(!(tbde->endpoints)) {
		locid_info(0,"%sScanning game %d - No endpoints to scan.",
			(config->scan_dry_run)?"DRY RUN ":"",
			tbde->id
		);
		return;
	}

	pc = new_proxy_conn();
	locid_info(pc,"New proxy connection [%d] for scanner.", pc->id);
	pc->scanner = tbde;

	char *epurl = (char *)(g_list_first(tbde->endpoints)->data);

	locid_info(pc,"%sScanning game %d %s",
		(config->scan_dry_run)?"DRY RUN ":"",
		tbde->id,
		epurl
	);

	/* dry_run isn't documented in the config file, but if it is set, the
	 * scanner will do everything except actually connect to the game in
	 * question.  Useful for testing scan parameters and stuff. */
	if(config->scan_dry_run) {
		/* simulate an answer, but do not actually connect. */
		scanner_update_status(pc,DBSTATUS_NOT_CHECKED);
		loci_proxy_shutdown(pc);
	} else {
		/* MAKE IT SO! ENGAGE! TO INFINITY AND BEYOND! DAMN THE TORPEDOES!
		 * MUSH, YOU HUSKIES! MAKE IT BE HAPPENING! SAFETIES OFF WEAPONS HOT.
		 * OPEN FIRE, ALL WEAPONS! ...and dispatch War Rocket Ajax to bring
		 * back his body. */
		endpoint_req_t *req = loci_endpoint_from_url(pc,epurl);
		loci_connect_to_endpoint(pc,req);
		free_endpoint_req(req);
	}

	return;
}

/* called by loci_proxy_shutdown when it sees there is a scanner entry on the
 * PC.  Writes the final result of the host scan to the database. */
void scanner_finalize(proxy_conn_t *pc) {
	

	if(!(pc && pc->scanner)) return;

	GList *endpoints = pc->scanner->endpoints;
	char *epurl = (char *)(g_list_first(endpoints)->data);

	locid_info(pc,"Scanned game id %d %s is %d %s",
		pc->scanner->id,
		epurl,
		pc->scanner->status,
		(pc->scanner->status==DBSTATUS_APPROVED)?"UP":"DOWN"
	);

	/* If it came back as not up, pop the epurl off the list, and re-schedule
	 * the next endpoint url for scanning. */
	if(pc->scanner->status!=DBSTATUS_APPROVED) {
		if(g_list_length(endpoints) > 1) {
			/* take ownership of the tbde entry from the pc */
			struct scan_tbd_entry *tbde = pc->scanner;
			pc->scanner = NULL;
			
			/* pop off the topmost endpoint url that was just scanned. */
			endpoints = tbde->endpoints;
			g_free(endpoints->data);
			endpoints = g_list_delete_link(endpoints,endpoints);
			tbde->endpoints = endpoints;

			locid_debug(DEBUG_SCAN,NULL,
				"endpoint for game %d was status %d. Trying next endpoint.",
				tbde->id,
				tbde->status
			);
			scanner_dispatch(tbde);
			return;
		}
	}

	locid_debug(DEBUG_SCAN,NULL,"Finalizing scan of game %d, status %d",
		pc->scanner->id,
		pc->scanner->status
	);

	char *sqlstr = NULL;
	if(pc->scanner->status != pc->scanner->laststatus) {
		/* change of status */
		sqlstr = sqlite3_mprintf(
			"insert into scan ( game, lastscan, status, since ) "
			"values ( %d, CURRENT_TIMESTAMP, %d, CURRENT_TIMESTAMP ) "
			"on CONFLICT (game) do update set "
			"lastscan = CURRENT_TIMESTAMP, "
			"status=excluded.STATUS, "
			"since= CURRENT_TIMESTAMP "
			";",
			pc->scanner->id,
			pc->scanner->status
		);
	} else {
		sqlstr = sqlite3_mprintf(
			"insert into scan ( game, lastscan, status ) "
			"values ( %d, CURRENT_TIMESTAMP, %d) "
			"on CONFLICT (game) do update set "
			"lastscan = CURRENT_TIMESTAMP, "
			"status=excluded.STATUS "
			";",
			pc->scanner->id,
			pc->scanner->status
		);
	}

	game_db_exec(pc,sqlstr);
	sqlite3_free(sqlstr);

	/* update the greeting if the scan was successful. */
	if(pc->scanner->status == DBSTATUS_APPROVED) {
		/* change of status */
		sqlstr = sqlite3_mprintf(
			"insert into greeting ( game, lastscan, splash ) "
			"values ( %d, CURRENT_TIMESTAMP, %Q ) "
			"on CONFLICT (game) do update set "
			"lastscan = CURRENT_TIMESTAMP, "
			"splash=excluded.splash"
			";",
			pc->scanner->id,
			pc->scanner->greeting->str
		);
		game_db_exec(pc,sqlstr);
		sqlite3_free(sqlstr);
	}

	/* in forced scanner mode, print the updated stats immediately. */
	if(config->scan_forced) {
		fprintf(stdout,"---- %d %s ----\n",
			pc->scanner->id,
			epurl
		);
		game_db_list_info(pc->scanner->id);
	}

	free_scan_tbd_entry(pc->scanner);
	pc->scanner = NULL;

}

/* called by game.c and scan.c to update the scan status at various points in
 * the connection establishment. */
void scanner_update_status(proxy_conn_t *pc,int dbstatus) {
	
	if(!(pc && pc->scanner)) return;
	pc->scanner->status = dbstatus;
}

/* client code can shunt over to here if client doesn't really exist because of
 * scanner mode, to fake what the client might need to do.*/
void loci_scanner_send_cmd(proxy_conn_t *pc, char cmd, char *in, size_t len) {
	if(cmd == GMCP_DATA) {
		// mock scanner client may want to see and trigger on a gmcp message.
		json_object *gmcp = loci_gmcp_parse(pc,in,len);
	
		const char *module = json_object_get_string(
			json_object_object_get(gmcp,"module")
		);

		if(!strcmp(module,"Core.Enable")) {
			loci_scanner_mock_gmcp_hello(pc);
			loci_scanner_mock_gmcp_supports(pc);
		}

		json_object_put(gmcp);
	}
	return;
}

/* locibot's mock client gmcp hello message */
void loci_scanner_mock_gmcp_hello(proxy_conn_t *pc) {

	json_object *hello = json_object_new_object();

	json_object_object_add(hello,"client",
		json_object_new_string(LOCID_SCANNERNAME)
	);
	json_object_object_add(hello,"version",
		json_object_new_string(LOCITERM_VERSION)
	);

	loci_game_send_gmcp_json(pc,"Core.Hello",hello);

	json_object_put(hello);

}

/* locibot's mock client gmcp supports message */
void loci_scanner_mock_gmcp_supports(proxy_conn_t *pc) {

	/* locid doesn't really "speak" gmcp per se, but when the scanner runs, it
	 * wants to try to negotiate GMCP for stats purposes.  So this is a set of
	 * mock gmcp packages that locibot will claim to understand. */

	char *modules[] = {
		"Char.Login 2",
		"Client.Media 1",
		"Loci.Clihelper 1",
		"Loci.Hotkey 2",
		"Loci.Menu 1"
	};

	json_object *sups = json_object_new_array();

	for(int i=0;i<ARRAY_SIZE(modules);i++) {
		json_object_array_add(sups,
			json_object_new_string(modules[i])
		);
	}

	loci_game_send_gmcp_json(pc,"Core.Supports.Set",sups);
	json_object_put(sups);

}
