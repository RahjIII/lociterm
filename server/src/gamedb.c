/* gamedb.c - <comment goes here> */
/* Created: Sun Aug 18 10:43:34 AM EDT 2024 malakai */
/* Copyright © 2024 Jeffrika Heavy Industries */
/* $Id: gamedb.c,v 1.7 2024/11/26 05:33:10 malakai Exp $ */

/* Copyright © 2022-2024 Jeff Jahr <malakai@jeffrika.com>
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
#include <json-c/json.h>
#include <sqlite3.h>

#include "locid.h"
#include "debug.h"
#include "libtelnet.h"
#include "telnet.h"
#include "scan.h"
#include "proxy.h"
#include "endpoint.h"

#include "gamedb.h"

/* local #defines */

/* structs and typedefs */

/* local variable declarations */

char *dbstatus_str[] = {
	[DBSTATUS_NULL] = 			"Unknown",
	[DBSTATUS_APPROVED] = 		"Approved",
	[DBSTATUS_NOT_CHECKED] =	"Not Checked",
	[DBSTATUS_NO_ANSWER] = 		"No Answer",
	[DBSTATUS_BAD_PROTOCOL] =	"Bad Protocol",
	[DBSTATUS_BANNED] = 		"Banned",
	[DBSTATUS_REDACTED] = 		"Hidden",
	[DBSTATUS_MAX] = 			"Max"
};

/* database_version doesn't have to go up by 1, but it must never go down. */
int database_version = 261217;

char database_definition[] = \
	"CREATE TABLE IF NOT EXISTS DBVERSION ( "
		"VERSION INTEGER,"
		"CREATED DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP "
	");"
	"CREATE TABLE IF NOT EXISTS GAMEDBSTATUS ("
		"ID INTEGER NOT NULL PRIMARY KEY, "
		"STATUS TEXT "
	");"

	"CREATE TABLE IF NOT EXISTS GAMEDB ( "
		"ID INTEGER NOT NULL PRIMARY KEY AUTOINCREMENT, "
		"STATUS INTEGER, "
		"HOST TEXT NOT NULL, "
		"NAME TEXT, "
		"DEFAULT_GAME INTEGER NOT NULL DEFAULT 0, "
		"CREATED DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP, "
		"LAST_CONNECTION DATETIME, "
		"LAST_MSSP DATETIME, "
		"LAST_MSSP_ID INTEGER DEFAULT NULL, "
		"GAME_UPDATED DATETIME, "
		"WEBSITE TEXT, "
		"ICON TEXT, "
		"FOREIGN KEY(STATUS) REFERENCES GAMEDBSTATUS(ID), "
		"FOREIGN KEY(LAST_MSSP_ID) REFERENCES MSSP(ID) "
	"); "

	"CREATE TABLE IF NOT EXISTS MSSP ( "
		"ID INTEGER NOT NULL PRIMARY KEY, "
		"GAME INTEGER NOT NULL, "
		"CREATED DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP, "
		"MSSP JSONB, "
		"FOREIGN KEY(GAME) REFERENCES GAMEDB(ID) "
	");"
	"CREATE INDEX IF NOT EXISTS MSSP_IDX "
		"ON MSSP "
		"(CREATED) "
	";"
	"CREATE TABLE IF NOT EXISTS MSSP_HISTORY ( "
		"GAME INTEGER NOT NULL, "
		"CREATED DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP, "
		"DELTA JSONB, "
		"NOTABLE INTEGER NOT NULL DEFAULT 0 "
		"FOREIGN KEY(GAME) REFERENCES GAMEDB(ID) "
	");"
	"CREATE TABLE IF NOT EXISTS SCAN ( "
		"GAME INTEGER NOT NULL PRIMARY KEY, "
		"LASTSCAN DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP, "
		"STATUS INTEGER NOT NULL DEFAULT 2, "
		"SINCE DATETIME, "
		"FOREIGN KEY(GAME) REFERENCES GAMEDB(ID),"
		"FOREIGN KEY(STATUS) REFERENCES GAMEDBSTATUS(ID) "
	");"
	"CREATE TABLE IF NOT EXISTS TELOPTS ( "
		"GAME INTEGER NOT NULL, "
		"TELOPT INTEGER, "
		"US INTEGER NOT NULL, "
		"THEM INTEGER NOT NULL, "
		"FOREIGN KEY(GAME) REFERENCES GAMEDB(ID) "
	");"
	"CREATE TABLE IF NOT EXISTS TELOPT_NAMES ( "
		"TELOPT INTEGER NOT NULL PRIMARY KEY, "
		"NAME TEXT "
	");"
	"CREATE TABLE IF NOT EXISTS GREETING ( "
		"GAME INTEGER NOT NULL PRIMARY KEY, "
		"LASTSCAN DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP, "
		"SPLASH BLOB, "
		"FOREIGN KEY(GAME) REFERENCES GAMEDB(ID)"
	");"
	"CREATE TABLE IF NOT EXISTS LOCATORS ("
		"GAME INTEGER NOT NULL, "
		"STATUS INTEGER NOT NULL DEFAULT 2, "
		"PRIORITY INTEGER DEFAULT 100, "
		"URL TEXT, "
		"SUGGESTED_BY TEXT, "
		"LAST_USED DATETIME, "
		"UNIQUE(GAME,URL) ON CONFLICT IGNORE, "
		"FOREIGN KEY(GAME) REFERENCES GAMEDB(ID) "
		"FOREIGN KEY(STATUS) REFERENCES GAMEDBSTATUS(ID) "
	");"
	"CREATE TABLE IF NOT EXISTS SUPPORTS ( "
		"GAME INTEGER NOT NULL, "
		"MODULE TEXT, "
		"FOREIGN KEY(GAME) REFERENCES GAMEDB(ID) "
	");"
	"CREATE INDEX IF NOT EXISTS SUPPORTS_IDX "
		"ON SUPPORTS (MODULE) "
	";"
	;

/* local function declarations */
int game_db_port_is_banned(int port);
int game_db_exec(proxy_conn_t *pc,char *sqlstr);
int game_db_is_mssp_updated(json_object *new, json_object *old);
GString *strip_ansi(char *in, int keepcolor);
json_object *loci_json_iter(json_object *j, int *idx);
json_object *game_db_get_server_search_fts(char *search);
json_object *game_db_get_server_search_std(char *search);
json_object *game_db_get_mssp(int gameid);
json_object *game_db_mssp_delta(json_object *new, json_object *old);
int game_db_get_notable_count(int gameid, int intervalsec);

/* Creates a new DB if configured one can't be opened. */
int game_db_init(char *filename) {

	sqlite3 *db=NULL;
	sqlite3_stmt *stmt=NULL;
	char *sqlstr=NULL;
	char *errmsg;

	FILE *cin;
	if( (cin=fopen(filename,"r+")) ) {
		fclose(cin);
		locid_debug(DEBUG_DB,NULL,"db already exists.",filename);
		return(1);
	}

	locid_debug(DEBUG_DB,NULL,"db %s doesn't exist.",filename);

	/* create the db. */
	if ( (sqlite3_open(config->db_location, &db) != SQLITE_OK) ) {
		locid_debug(DEBUG_DB,NULL,"Ooops.  %s",sqlite3_errmsg(db));
		return(-1);
	}

	if ( (sqlite3_exec(db, database_definition, NULL, NULL, &errmsg)) != SQLITE_OK ) {
		locid_debug(DEBUG_DB,NULL,"Ooops. %s",errmsg);
		if(errmsg) sqlite3_free(errmsg);
		sqlite3_close(db);
		return(-1);
	}

	/* add the dbstatus definitions. */
	for(int i=1;i<DBSTATUS_MAX;i++) {
		sqlstr = sqlite3_mprintf(
			"INSERT INTO GAMEDBSTATUS (ID,STATUS) VALUES (%d, %Q);",
			i, dbstatus_str[i]
		);
		if ( (sqlite3_exec(db, sqlstr, NULL, NULL, &errmsg)) != SQLITE_OK ) {
			locid_debug(DEBUG_DB,NULL,"Ooops. '%s' %s",sqlstr,errmsg);
			if(errmsg) sqlite3_free(errmsg);
		}
		sqlite3_free(sqlstr);
	}

	sqlstr = sqlite3_mprintf(
		"INSERT INTO \
			DBVERSION (VERSION) \
			VALUES (%d) \
		;",
		database_version
	);
	game_db_exec(NULL,sqlstr);
	sqlite3_free(sqlstr);

	game_db_update_telopt_names();

	locid_debug(DEBUG_DB,NULL,"db created.",filename);

	return(1);
}


/* this does not include numeric addresses. */
int hostname_looks_valid(char *host) {

	int someletter=0;

	if(!host) return(0);
	if(!*host) return(0);
	if(strlen(host) > 253) return(0);

	if(hostname_looks_numeric(host)) {
		return(1);
	}

	for(char *c=host;*c;c++) {
		if( isalpha(*c) ) {
			someletter++;
		}
		if( !isalnum(*c) ) {
			if( (*c != '.') && 
				(*c != '-') &&
				(*c != ':')
			) {
				return(0);
			}
		} 
	}
	if(someletter == 0) {
		return(0);
	}
	return(1);
}

/* what it says on the tin, but only in terms of characters. */
int hostname_looks_numeric(char *host) {

	int someletter=0;

	if(!host) return(0);
	if(!*host) return(0);
	if(strlen(host) > 253) return(0);
	for(char *c=host;*c;c++) {
		if( !isxdigit(*c) ) {
			if( (*c != '.') && 
				(*c != ':')
			) {
				return(0);
			}
		}
	}
	return(1);
}

/* return a jobj from db for first matching endpoint, based on status.  This is
 * the format used by pc->game_db_entry! */
json_object *game_db_endpoint_lookup(endpoint_req_t *endpoint) {

	char *url;

	sqlite3 *db;
	sqlite3_stmt *stmt;
	json_object *jobj=NULL;
	char *sqlstr;

	if(!config->db_inuse) { 
		return(NULL);
	}

	if(!endpoint) return(NULL);

	url = loci_endpoint_to_url(endpoint);

	if ( (sqlite3_open(config->db_location, &db) != SQLITE_OK) ) {
		locid_debug(DEBUG_DB,NULL,"Ooops.  %s",sqlite3_errmsg(db));
		return(NULL);
	}


	sqlstr = sqlite3_mprintf(
		"SELECT DISTINCT JSON_OBJECT( "
			"'id',ID, "
			"'name',NAME, "
			"'endpoint',endpoint, "
			"'epid',epid, "
			"'default_game',default_game, "
			"'icon',ICON, "
			"'status',STATUS, "
			"'default_game',DEFAULT_GAME, "
			"'game_updated',GAME_UPDATED, "
			"'epstatus',epstatus "
		") FROM ( "
			"select "
				"g.id, "
				"g.name, "
				"l.url as endpoint, "
				"l.rowid as epid, "
				"g.default_game, "
				"g.ICON,"
				"g.status, "
				"g.default_game, "
				"g.game_updated, "
				"l.status as epstatus "
			"FROM LOCATORS as l "
			"LEFT JOIN GAMEDB as g on g.id == l.game "
			"WHERE "
				"g.STATUS IS NOT NULL AND "
				"l.url is %Q COLLATE NOCASE "
			"ORDER BY g.STATUS "
			"LIMIT 1"
		"); ",
		url
	);

	free(url);

	if ( (sqlite3_prepare(db,sqlstr,-1,&stmt,NULL) != SQLITE_OK) ){
		locid_debug(DEBUG_DB,NULL,"Ooops.  %s",sqlite3_errmsg(db));
		sqlite3_free(sqlstr);
		sqlite3_close(db);
		return(NULL);
	}

	int row=0;
	while (sqlite3_step(stmt) != SQLITE_DONE) {
		jobj = json_tokener_parse((const char*)sqlite3_column_text(stmt, 0));
		row++;
		break;  // only want the first row.
	}

	sqlite3_free(sqlstr);
	sqlite3_finalize(stmt);

	if(jobj == NULL) {
		/* There was no match in the database. */
		locid_debug(DEBUG_DB,NULL,"No gamedb entry found.");
		return(NULL);
	}

	/* add in the endpoints to the returned object in priority order. */
	int gameid = json_object_get_int(json_object_object_get(jobj,"id"));

	locid_debug(DEBUG_DB,NULL,"Found gamedb id %d.",gameid);

	sqlstr = sqlite3_mprintf(
		"SELECT URL "
		"FROM LOCATORS WHERE GAME IS %d "
		"AND STATUS IN (%d,%d) "
		"ORDER BY PRIORITY DESC "
		";",
		gameid,
		DBSTATUS_APPROVED,
		DBSTATUS_NOT_CHECKED
	);

	if ( (sqlite3_prepare(db,sqlstr,-1,&stmt,NULL) != SQLITE_OK) ){
		locid_debug(DEBUG_DB,NULL,"Ooops.  %s",sqlite3_errmsg(db));
		sqlite3_free(sqlstr);
		sqlite3_close(db);
		return(NULL);
	}

	json_object *eobj= json_object_new_array();
	row=0;
	while (sqlite3_step(stmt) != SQLITE_DONE) {
		locid_debug(DEBUG_DB,NULL,"Adding locator %s",sqlite3_column_text(stmt, 0));
		json_object_array_add(eobj,
			json_object_new_string((const char*)sqlite3_column_text(stmt, 0))
		);
		row++;
	}
	json_object_object_add(jobj,"locators",eobj);
	sqlite3_free(sqlstr);
	sqlite3_finalize(stmt);


	/* add in the most recent mssp entry. */
	sqlstr = sqlite3_mprintf(
		"select mssp "
		"from mssp "
		"where game is %d "
		"order by created desc "
		"limit 1"
		";",
		gameid
	);
	if ( (sqlite3_prepare(db,sqlstr,-1,&stmt,NULL) != SQLITE_OK) ){
		locid_debug(DEBUG_DB,NULL,"Ooops.  %s",sqlite3_errmsg(db));
		sqlite3_free(sqlstr);
		sqlite3_close(db);
		return(NULL);
	}

	row=0;
	while (sqlite3_step(stmt) != SQLITE_DONE) {
		locid_debug(DEBUG_DB,NULL,"Adding MSSP entry");
		json_object *mobj = json_tokener_parse((const char*)sqlite3_column_text(stmt, 0));
		json_object_object_add(jobj,"mssp",mobj);
		row++;
		break; // we're only interested in the first row.
	}
	sqlite3_free(sqlstr);
	sqlite3_finalize(stmt);

	locid_debug(DEBUG_DB,NULL,"lookup found: %s",json_object_to_json_string(jobj));

	sqlite3_close(db);

	return(jobj);
}


int game_db_port_is_banned(int port) {

	if( (port < 0) || (port > 65535) ) {
		return(1);
	}

	GList *i = config->db_banned_ports;
	for(;i;i=i->next) {
		if( *(int*)(i->data) == port ) {
			return(1);
		}
	}
	return(0);

}

/* returns DBSTATUS_* of suggestion.  DBSTATUS doesn't have to come from the
 * db, if something is bad about the request or if the db isn't in use.*/
int game_db_suggest(proxy_conn_t *pc, endpoint_req_t *req) {

	sqlite3 *db=NULL;
	sqlite3_stmt *stmt=NULL;
	char *sqlstr;
	char *errmsg;
	json_object *jobj=NULL;
	json_object *lookup=NULL;
	int dbstatus;
	int retstatus;
	int do_not_save = 0;

	if(!req) return(DBSTATUS_BANNED);

	locid_info(pc,"Client requests connection to '%s'.",
		req->url
	);

	/* host should already have been validated, but this is important enough to
	 * check again, because it is going into a sql statement as a string. */
	
	if( (!hostname_looks_valid(req->host) ) ||
		((req->port < 0) || (req->port > 65535))
	) {
		/* this also means we aren't going to save the hostname in the db for
		 * posterity, or try looking it up in the db.  Who knows what kind of
		 * garbage it contains? */
		locid_debug(DEBUG_DB,NULL,"The endpoint '%s' isn't valid.",req->url);
		return(DBSTATUS_BANNED);
	}

	/* if the db is in use and contains this host and port, lets respect that
	 * decision.  */
	if(config->db_inuse) { 
		if( (lookup=game_db_endpoint_lookup(req)) ) {
			dbstatus = json_object_get_int(json_object_object_get(lookup,"status"));
			json_object_put(lookup);
			/* if status was in the database, return the status with no other checks.*/
			return(dbstatus);
		} else {
			locid_debug(DEBUG_DB,NULL,"'%s' is NOT in the db.",req->url);
			if(config->db_suggestions == DBSTATUS_BANNED) {
				locid_debug(DEBUG_DB,NULL,"Suggestions ARE NOT allowed by config.");
				return(DBSTATUS_BANNED);
			} else {
				locid_debug(DEBUG_DB,NULL,"Suggestions are allowed by config.");
			}
		}
	}

	/* OK, this is a newly suggested endpoint */

	/* lets take the default for new suggestions. */
	/* dbstatus = config->db_suggestions; */
	/* no, lets not. */
	dbstatus = DBSTATUS_NOT_CHECKED;

	if (dbstatus == DBSTATUS_BANNED) {
		/* corresponds to suggestions being neither "open" nor "queued" i.e.
		 * "closed"*/
		locid_debug(DEBUG_DB,NULL,"NOT saving suggestions, per config.");
		do_not_save = 1;
	}

	/* check for a valid port */
	if(game_db_port_is_banned(req->port)) {
		/* if the port IS on the banned list, and the protocol is NOT
		 * (websocket on port 80 or 443), save this request to the db for
		 * posterity as having been banned. */
		if( ! ((req->lws_method == NULL) && ((req->port == 80) || req->port == 443))) {
			dbstatus = DBSTATUS_BANNED;
		}
	} 

	/* Check the config option for allowing numeric ip addresses, ban if
	 * numeric and disallowed. */
	if( (!config->db_allow_numeric_ip) && hostname_looks_numeric(req->host)) {
		dbstatus = DBSTATUS_BANNED;
	} 

	/* if there's a protocol check that still needs doing , indicate that. */
	if( (dbstatus == DBSTATUS_APPROVED) && (config->db_min_protocol > 0)) {
		dbstatus = DBSTATUS_NOT_CHECKED;
	}

	/* Insert this suggestion into the db. */
	int newgameid = -1;
	if(config->db_inuse && !do_not_save) { 
		int ret = game_db_add_endpoint(
			req,dbstatus,
			loci_get_client_hostname(pc),
			&newgameid
		);
		if(ret != SQLITE_OK) {
			/* something bad happened, deny the suggestion. */
			return(DBSTATUS_BANNED);
		}
	}
	locid_debug(DEBUG_DB,pc,"New game id=%d for %s",newgameid,req->url);
	if(pc->game_db_entry) {
		json_object_put(pc->game_db_entry);
	}
	pc->game_db_entry = game_db_endpoint_lookup(req);

	/* and give an answer. */
	return(dbstatus);

}

/* zero on success, non zero on error. Always updates the active endpoint
 * status.  May update the overall game status. */
int game_db_update_status(proxy_conn_t *pc,int dbstatus) {

	char *sqlstr=NULL;

	/* get the current endpoint status */
	int epid = json_object_get_int(json_object_object_get(pc->game_db_entry,"epid"));
	int epstatus = json_object_get_int(json_object_object_get(pc->game_db_entry,"epstatus"));
	
	if(epid == 0) {
		locid_debug(DEBUG_DB,pc,"Couldn't find the epid in pc->game_db_entry.");
		return(-1);
	}

	/* Can always update the enpoint's status */
	sqlstr = sqlite3_mprintf(
		"UPDATE LOCATORS \
			SET STATUS = %d \
			WHERE \
			ROWID IS %d \
		;",
		dbstatus,epid
	);

	int ret = game_db_exec(pc,sqlstr);
	sqlite3_free(sqlstr);
	if(ret != SQLITE_OK) return(ret);

	/* and update the game_db_entry jobj with the current result. */
	json_object_object_del(pc->game_db_entry,"epstatus");
	json_object_object_add(pc->game_db_entry,"epstatus",
		json_object_new_int(dbstatus)
	);

	locid_debug(DEBUG_DB,pc,"Set epstatus to %d",dbstatus);

	/* Might be able to update the overall game status. */

	/* get the current overall game status */
	int gid = json_object_get_int(json_object_object_get(pc->game_db_entry,"id"));
	int gstatus = json_object_get_int(json_object_object_get(pc->game_db_entry,"status"));

	if(gid == 0) {
		locid_debug(DEBUG_DB,pc,"Couldn't find the gid in pc->game_db_entry.");
		return(-1);
	}

	if( (dbstatus == DBSTATUS_APPROVED) && ( 
			(gstatus == DBSTATUS_NULL) ||
			(gstatus == DBSTATUS_NOT_CHECKED) ||
			(gstatus == DBSTATUS_NO_ANSWER) ||
			(gstatus == DBSTATUS_BAD_PROTOCOL)
		) 
	) {

		sqlstr = sqlite3_mprintf(
			"UPDATE GAMEDB \
				SET STATUS = %d \
				WHERE \
				ID IS %d \
			;",
			dbstatus,gid
		);

		ret = game_db_exec(pc,sqlstr);
		sqlite3_free(sqlstr);

		/* and update the game_db_entry jobj with the result. */
		json_object_object_del(pc->game_db_entry,"status");
		json_object_object_add(pc->game_db_entry,"status",
			json_object_new_int(dbstatus)
		);
		locid_debug(DEBUG_DB,pc,"Set status to %d",dbstatus);

	}

	return(ret);

}

/* zero on success, non zero on error. */
int game_db_update_lastconnection(proxy_conn_t *pc) {

	char *sqlstr=NULL;
	int ret = SQLITE_OK;

	int id = json_object_get_int(json_object_object_get(pc->game_db_entry,"id"));
	if(id == 0) return(-1);

	sqlstr = sqlite3_mprintf(
		"UPDATE GAMEDB \
			SET LAST_CONNECTION = CURRENT_TIMESTAMP \
			WHERE \
			ID IS %d \
		;",
		id
	);

	ret = game_db_exec(pc,sqlstr);
	sqlite3_free(sqlstr);
	if(ret != SQLITE_OK) return(ret);

	int epid = json_object_get_int(json_object_object_get(pc->game_db_entry,"epid"));
	sqlstr = sqlite3_mprintf(
		"UPDATE LOCATORS \
			SET LAST_USED = CURRENT_TIMESTAMP \
			WHERE \
			ROWID IS %d \
		;",
		epid
	);

	ret = game_db_exec(pc,sqlstr);
	sqlite3_free(sqlstr);

	return(ret);

}

/* returns 0 on success (SQLITE_OK).  Non-zero on error.*/
int game_db_exec(proxy_conn_t *pc,char *sqlstr) {

	sqlite3 *db;
	char *errmsg;
	int ret;
	int id;

	/* locid_debug(DEBUG_DB,pc,"sql='%s'",sqlstr); */

	if ( (ret=sqlite3_open(config->db_location, &db)) != SQLITE_OK ) {
		locid_debug(DEBUG_DB,pc,"Ooops.  %s",sqlite3_errmsg(db));
		return(ret);
	}

	if ( (ret=sqlite3_exec(db, sqlstr, NULL, NULL, &errmsg)) != SQLITE_OK ) {
		locid_debug(DEBUG_DB,pc,"Ooops. '%s' -> %s",sqlstr, errmsg);
		if(errmsg) sqlite3_free(errmsg);
	} 
	sqlite3_close(db);


	return(ret);
}



/* zero on success, non zero on error. */
int game_db_update_mssp(proxy_conn_t *pc) {

	sqlite3 *db=NULL;
	sqlite3_stmt *stmt=NULL;
	char *sqlstr=NULL;
	char *errmsg=NULL;
	int ret;
	json_object *prevmssp = NULL;
	json_object *delta = NULL;

	int id = json_object_get_int(json_object_object_get(pc->game_db_entry,"id"));

	/* grab the most recently saved mssp data */
	prevmssp = game_db_get_mssp(id);

	/* look for any notable updates. */
	int updated = game_db_is_mssp_updated(pc->mssp,prevmssp);

	/* look into the history to find out how many notable updates have already
	 * happened inside the recently_updated interval. (This could be made into
	 * a different interval if need be, but for now just reuse the
	 * recently_updated one.)*/
	int update_count = game_db_get_notable_count(
		id,
		config->mssp_recently_updated*3600
	);

	/* Regardless of update status, store the current MSSP data.  The update
	 * status only triggers on certain fields, and it ignores others, like
	 * PLAYER count for example.  I want to keep all of the mssp data for
	 * posterity in case I decide to do something else with it later.
	 * (Although probably not with PLAYER count, because it is a misleading
	 * stat and is commonly manipulated. */

	/* grab a delta between new and old */
	delta = game_db_mssp_delta(pc->mssp,prevmssp);
	
	/* extract some fields to save in the gamedb table. */
	const char *icon = json_object_get_string(
		json_object_object_get(pc->mssp,"ICON")
	);
	const char *website = json_object_get_string(
		json_object_object_get(pc->mssp,"WEBSITE")
	);
	const char *name = json_object_get_string(
		json_object_object_get(pc->mssp,"NAME")
	);

	ret = sqlite3_open(config->db_location, &db);
	if ( ret != SQLITE_OK ) {
		locid_debug(DEBUG_DB,NULL,"Open. %s",sqlite3_errmsg(db));
		goto cleanup;
	}
	
	/* being done as one big transaction to keep the tables consistent. */
	sqlstr = sqlite3_mprintf("BEGIN TRANSACTION;");
	ret=sqlite3_exec(db, sqlstr, NULL, NULL, &errmsg);
	if ( ret != SQLITE_OK ) goto cleanup;

	/* save the mssp_history data. */
	if(json_object_object_length(delta) != 0) {
		sqlite3_free(sqlstr);
		sqlstr = sqlite3_mprintf(
			"INSERT INTO MSSP_HISTORY (GAME,CREATED,DELTA,NOTABLE) VALUES ( "
				"%d, "
				"(SELECT COALESCE(LAST_MSSP,CURRENT_TIMESTAMP) FROM GAMEDB WHERE id = %d), "
				"%Q, "
				"%d "
			");",
			id, id, json_object_to_json_string(delta),
			(updated>0)?1:0
		);
		ret=sqlite3_exec(db, sqlstr, NULL, NULL, &errmsg);
		if ( ret != SQLITE_OK ) goto cleanup;
	}
	
	/* remove the previous mssp data. */
	sqlite3_free(sqlstr);
	sqlstr = sqlite3_mprintf(
		"DELETE FROM MSSP WHERE ROWID IS "
			"(SELECT LAST_MSSP_ID FROM GAMEDB WHERE id = %d); ",
		id
	);
	ret=sqlite3_exec(db, sqlstr, NULL, NULL, &errmsg);
	if ( ret != SQLITE_OK ) goto cleanup;

	/* save the new mssp data. */
	sqlite3_free(sqlstr);
	sqlstr = sqlite3_mprintf(
		"INSERT INTO MSSP (GAME,MSSP) VALUES (%d,%Q);",
		id, json_object_to_json_string(pc->mssp)
	);
	ret=sqlite3_exec(db, sqlstr, NULL, NULL, &errmsg);
	if ( ret != SQLITE_OK ) goto cleanup;


	/* update the gamedb table. */
	sqlite3_free(sqlstr);
	sqlstr = sqlite3_mprintf(
		"UPDATE GAMEDB SET "
			"LAST_MSSP_ID = LAST_INSERT_ROWID(), "
			"LAST_MSSP = CURRENT_TIMESTAMP, "
			"ICON = %Q, "
			"WEBSITE = %Q, "
			"NAME = %Q "
			"WHERE id = %d; ",
		icon,website,name,
		id
	);
	ret=sqlite3_exec(db, sqlstr, NULL, NULL, &errmsg);
	if ( ret != SQLITE_OK ) goto cleanup;

	/* only tip the main gamebd.game_updated flag if a significant change was
	 * detected this time, AND there weren't already too many notable updates
	 * marked in the mssp_history for the recent period. This will prevent
	 * games that do (for example) a nightly "codebase" update from always
	 * showing up on the updated list.  */
	if(updated && (update_count < 1)) {
		sqlite3_free(sqlstr);
		sqlstr = sqlite3_mprintf(
			"UPDATE GAMEDB SET "
				"GAME_UPDATED = CURRENT_TIMESTAMP "
				"WHERE ID IS %d "
			";",
			id
		);
		ret=sqlite3_exec(db, sqlstr, NULL, NULL, &errmsg);
		if ( ret != SQLITE_OK ) goto cleanup;
	}

	/* and make it so. */
	sqlite3_free(sqlstr);
	sqlstr = sqlite3_mprintf("COMMIT;");
	ret=sqlite3_exec(db, sqlstr, NULL, NULL, &errmsg);
	if ( ret != SQLITE_OK ) goto cleanup;

	/* normal end of flow. */

	/* cleanup before leaving. */
	cleanup: {

		if(ret != SQLITE_OK) {
			locid_debug(DEBUG_DB,NULL,"Ooops, %s. sql='%s'",
				sqlite3_errmsg(db),
				sqlstr
			);
		}

		if(prevmssp) json_object_put(prevmssp);
		if(delta) json_object_put(delta);
		if(errmsg) sqlite3_free(errmsg);
		if(sqlstr) sqlite3_free(sqlstr);
		if(stmt) sqlite3_finalize(stmt);
		if(db) sqlite3_close(db);
	}

	/* now that we have updated the mssp, try and learn any new endpoints from
	 * it. */
	game_db_learn_mssp_endpoints(pc);

	return(ret);

}


void game_db_learn_mssp_endpoints(proxy_conn_t *pc) {
	
	if(!pc) return;
	if(!pc->mssp) return;

	char *hostname=NULL;
	json_object *jobj = NULL;
	json_object *iobj = NULL;
	int port = 0;
	char url[8192];
	int gameid = -1;
	int array_len;
	int idx;
	endpoint_req_t *ep = NULL;

	if((gameid = game_db_get_gameid(pc)) == -1) {
		/* gotta have a gameid first. */
		return;
	}

	/* respect the HOSTNAME component from MSSP if it exists */
	jobj = json_object_object_get(pc->mssp,"HOSTNAME");
	if(jobj) {
		hostname = strdup(json_object_get_string(jobj));
	} else {
		/* otherwise, inherit from the current endpoint. */
		const endpoint_req_t *ep = loci_get_game_endpoint(pc);
		if(!ep) {
			locid_debug(DEBUG_MSSP,pc,"Can't figure out the HOSTNAME from mssp for endpoint learning.", url);
			return;
		}
		hostname = strdup(ep->host);
	}

	/* add the telnet PORT(s).  Using loci_json_iter will handle either a
	 * singlton value, or an array of values. */
	jobj = json_object_object_get(pc->mssp,"PORT");
	idx = 0;
	while( (iobj=loci_json_iter(jobj,&idx)) ) {
		g_snprintf(url,sizeof(url),"telnet://%s:%d",
			hostname,
			json_object_get_int(iobj)
		);
		if( !(ep = loci_endpoint_from_url(pc,url)) ) {
			locid_debug(DEBUG_MSSP,pc,"invalid url for endpoint '%s'", url);
		} else {
			game_db_add_endpoint(ep, DBSTATUS_NOT_CHECKED, 
				"MSSP TELNET", &gameid
			);
			free_endpoint_req(ep);
		}
	}

	/* add the telnet SSL(s).  Using loci_json_iter will handle either a
	 * singlton value, or an array of values. */
	jobj = json_object_object_get(pc->mssp,"SSL");
	idx = 0;
	while( (iobj=loci_json_iter(jobj,&idx)) ) {
		g_snprintf(url,sizeof(url),"telnets://%s:%d",
			hostname,
			json_object_get_int(iobj)
		);
		if( !(ep = loci_endpoint_from_url(pc,url)) ) {
			locid_debug(DEBUG_MSSP,pc,"invalid url for endpoint '%s'", url);
		} else {
			game_db_add_endpoint(ep, DBSTATUS_NOT_CHECKED, 
				"MSSP SSL", &gameid
			);
			free_endpoint_req(ep);
		}
	}


	/* add the websockets. again, there could be more than one in this field. */
	jobj = json_object_object_get(pc->mssp,"WEBSOCKET");
	idx = 0;
	while( (iobj=loci_json_iter(jobj,&idx)) ) {
		const char *url = json_object_get_string(iobj);
		if( !(ep = loci_endpoint_from_url(pc,url)) ) {
			locid_debug(DEBUG_MSSP,pc,"invalid url for endpoint '%s'", url);
		} else {
			game_db_add_endpoint(ep, DBSTATUS_NOT_CHECKED, 
				"MSSP WEBSOCKET", &gameid
			);
			free_endpoint_req(ep);
		}
	}

}

/* returns the overall status of the game. */
int game_db_get_status(proxy_conn_t *pc) {
	return(json_object_get_int(json_object_object_get(pc->game_db_entry,"status")));
}

/* returns the id of the game. */
int game_db_get_gameid(proxy_conn_t *pc) {
	if(!pc->game_db_entry) return(-1);
	return(json_object_get_int(json_object_object_get(pc->game_db_entry,"id")));
}

/* returns the status of the current endpoint. */
int game_db_get_epstatus(proxy_conn_t *pc) {
	return(json_object_get_int(json_object_object_get(pc->game_db_entry,"epstatus")));
}

/* returns the epid of the endpoint. */
int game_db_get_epid(proxy_conn_t *pc) {
	if(!pc->game_db_entry) return(-1);
	return(json_object_get_int(json_object_object_get(pc->game_db_entry,"epid")));
}

int game_db_get_default_game(proxy_conn_t *pc) {
	return(json_object_get_int(json_object_object_get(pc->game_db_entry,"default_game")));
}

/* return a jobj from db showing sorted list of playable games. */
json_object *game_db_get_server_list(char *search) {

	sqlite3 *db;
	sqlite3_stmt *stmt;
	json_object *jobj=NULL;
	json_object *sobj=NULL;
	json_object *aobj=NULL;
	json_object *dobj=NULL;
	char *sqlstr;
	char pat[128];

	if(!config->db_inuse) { 
		
		jobj = json_object_new_object();
		aobj = json_object_new_array();
		json_object_object_add(jobj, "servers", aobj);
		dobj = json_object_new_object();

		json_object_object_add(dobj, "name",	
			json_object_new_string(config->game_name)
		);
		json_object_object_add(dobj, "endpoint",
			json_object_new_string(config->game_default_endpoint)
		);
		json_object_object_add(dobj, "default_game",
			json_object_new_int(1)
		);
		json_object_array_add( aobj, dobj );
	} else {

		if(search && strlen(search)>=3) {
			aobj = game_db_get_server_search_fts(search);
		} else {
			aobj = game_db_get_server_search_std(NULL);
		}

		if(!aobj) {
			aobj = json_object_new_array();
		} else {
			/* strip out any zero or null items from the aobj, so as to save a
			 * little network bandwidth. */
			int len = json_object_array_length(aobj);
			for(int i=0;i<len;i++) {
				dobj = json_object_array_get_idx(aobj,i);
				json_object_object_foreach(dobj,key,val) {
					if(json_object_get_type(val) == json_type_int) {
						if(json_object_get_int(val) == 0) {
							json_object_object_del(dobj,key);
						}
					}
					if(json_object_get_type(val) == json_type_null) {
						json_object_object_del(dobj,key);
					}
				}
			}
		}

		jobj = json_object_new_object();
		json_object_object_add(jobj, "servers", aobj);

		locid_debug(DEBUG_DB,NULL,json_object_to_json_string(jobj));

	}

	/* let 'em know if suggestions are allowed.  The ui may or may not make use
	 * of this information, but at least make it avaialble. */
	dobj = json_object_new_object();
	json_object_object_add(jobj, "suggestions",	
		json_object_new_int(
			(config->db_suggestions==DBSTATUS_BANNED)?0:1
		)
	);

	return(jobj);
}

/* returns a json array object containing the matching servers. */
json_object *game_db_get_server_search_fts(char *search) {

	sqlite3 *db;
	sqlite3_stmt *stmt=NULL;
	json_object *aobj=NULL;
	json_object *dobj=NULL;
	char *sqlstr=NULL;
	char *errmsg=NULL;
	int ret = SQLITE_OK;

	if ( (sqlite3_open(config->db_location, &db) != SQLITE_OK) ) {
		locid_debug(DEBUG_DB,NULL,"Ooops.  %s",sqlite3_errmsg(db));
		return(NULL);
	}

	/* being done as one big transaction so as to rollback the virt table. */
	sqlstr = sqlite3_mprintf("BEGIN TRANSACTION;");
	ret=sqlite3_exec(db, sqlstr, NULL, NULL, &errmsg);
	if ( ret != SQLITE_OK ) goto cleanup;

	/* create the vtable */
	sqlite3_free(sqlstr);
	sqlstr = sqlite3_mprintf(
		"CREATE VIRTUAL TABLE IF NOT EXISTS search "
		"USING FTS5(id,host,mssp,tokenize = 'trigram');"
	);
	ret=sqlite3_exec(db, sqlstr, NULL, NULL, &errmsg);
	if ( ret != SQLITE_OK ) goto cleanup;

	/* populate the fts table. */
	sqlite3_free(sqlstr);
	sqlstr = sqlite3_mprintf(
		"INSERT INTO search "
		"select g.id,g.host, "
		"CONCAT( "
		"IIF(json_extract(m.mssp,'$.\"ANSI\"') is '1','ANSI ',NULL), "
		"IIF(json_extract(m.mssp,'$.\"GMCP\"') is '1','GMCP ',NULL), "
		"IIF(json_extract(m.mssp,'$.\"HIRING BUILDERS\"') is '1','HIRING BUILDERS ',NULL), "
		"IIF(json_extract(m.mssp,'$.\"HIRING CODERS\"') is '1','HIRING CODERS ',NULL), "
		"IIF(json_extract(m.mssp,'$.\"MCMP\"') is '1','MCMP ',NULL), "
		"IIF(json_extract(m.mssp,'$.\"UTF-8\"') is '1','UTF-8 ',NULL), "
		"IIF(json_extract(m.mssp,'$.\"VT100\"') is '1','VT100 ',NULL), "
		"IIF(json_extract(m.mssp,'$.\"PAY FOR PERKS\"') is '1','PAY FOR PERKS ',NULL), "
		"IIF(json_extract(m.mssp,'$.\"PAY TO PLAY\"') is '1','PAY TO PLAY ',NULL), "
		"IIF(json_extract(m.mssp,'$.\"ADULT MATERIAL\"') is '1','ADULT MATERIAL ',NULL), "
		"IIF(json_extract(m.mssp,'$.\"XTERM 256 COLORS\"') is '1','XTERM 256 COLORS ',NULL), "
		"IIF(json_extract(m.mssp,'$.\"XTERM TRUE COLORS\"') is '1','XTERM TRUE COLORS ',NULL), "
		"IIF(json_extract(m.mssp,'$.\"WEBSOCKET\"') is NULL,NULL,'WEBSOCKET WSS encrypted'), "
		"IIF(CAST(json_extract(m.mssp,'$.\"SSL\"') AS INTEGER) > 1,'TELNETS SSL TLS encrypted',NULL), "
		"json_extract(m.mssp,'$.CODEBASE'),' ', "
		"json_extract(m.mssp,'$.CONTACT'),' ', "
		"json_extract(m.mssp,'$.CREATED'),' ', "
		"json_extract(m.mssp,'$.DESCRIPTION'),' ', "
		"json_extract(m.mssp,'$.FAMILY'),' ', "
		"json_extract(m.mssp,'$.GAMEPLAY'),' ', "
		"json_extract(m.mssp,'$.GAMESYSTEM'),' ', "
		"json_extract(m.mssp,'$.GENRE'),' ', "
		"json_extract(m.mssp,'$.HOSTNAME'),' ', "
		"json_extract(m.mssp,'$.LANGUAGE'),' ', "
		"json_extract(m.mssp,'$.LOCATION'),' ', "
		"json_extract(m.mssp,'$.NAME'),' ', "
		"json_extract(m.mssp,'$.STATUS'),' ', "
		"json_extract(m.mssp,'$.PORT'),' ', "
		"json_extract(m.mssp,'$.SSL'),' ', "
		"json_extract(m.mssp,'$.SUBGENRE'),' ' "
		") "
		"from gamedb as g "
		"left join mssp as m on (g.last_mssp_id == m.id); "
	);

	ret=sqlite3_exec(db, sqlstr, NULL, NULL, &errmsg);
	if ( ret != SQLITE_OK ) goto cleanup;

	/* run the query for the jobj. */
	sqlite3_free(sqlstr);
	sqlstr = sqlite3_mprintf(
		"SELECT JSON_OBJECT("
			"'name',NAME, "
			"'endpoint', ENDPOINT, "
			"'default_game', DEFAULT_GAME, "
			"'updated', UPDATED "
		") FROM ( "
			"SELECT DISTINCT "
				"g.NAME as NAME, "
				"DEFAULT_GAME, "
				"IIF( (UNIXEPOCH(CURRENT_TIMESTAMP)-UNIXEPOCH(GAME_UPDATED))/3600 <= %d ,1,0) "
					"as UPDATED, "
				"l.url as ENDPOINT "
			"FROM GAMEDB AS g "
			"LEFT JOIN ( "
				"SELECT "
					"GAME, MAX(PRIORITY), URL "
				"FROM LOCATORS "
				"WHERE STATUS NOT IN (%d,%d) "
				"GROUP BY GAME "
			") AS l on l.game == g.id "
			"WHERE "
				"(STATUS IS %d) "
				"AND ("
					"g.id IN (SELECT id FROM search(%Q)) "
				") "
			"GROUP BY g.ID "
			"ORDER BY "
				"DEFAULT_GAME DESC, "
				"UPDATED DESC, "
				// "(LAST_MSSP IS NULL) asc, "
				"LAST_CONNECTION DESC "
			"LIMIT 52"
		");",
		config->mssp_recently_updated,
		DBSTATUS_BANNED,
		DBSTATUS_REDACTED,
		DBSTATUS_APPROVED,
		search
	);

	if ( (sqlite3_prepare(db,sqlstr,-1,&stmt,NULL) != SQLITE_OK) ){
		goto cleanup;
	}

	aobj = json_object_new_array();

	while (sqlite3_step(stmt) == SQLITE_ROW) {
		dobj = json_tokener_parse((const char*)sqlite3_column_text(stmt, 0));
		json_object_array_add( aobj, dobj );
	}

	/* clean up the virutal table with a rollback. */
	sqlite3_free(sqlstr);
	sqlstr = sqlite3_mprintf("ROLLBACK;");
	ret=sqlite3_exec(db, sqlstr, NULL, NULL, &errmsg);
	if ( ret != SQLITE_OK ) goto cleanup;

	cleanup: {
		if(ret != SQLITE_OK) {
			locid_debug(DEBUG_DB,NULL,"Ooops, %s. sql='%s'",
				sqlite3_errmsg(db),
				sqlstr
			);
		}
		if(errmsg) sqlite3_free(errmsg);
		if(sqlstr) sqlite3_free(sqlstr);
		if(stmt) sqlite3_finalize(stmt);
		if(db) sqlite3_close(db);
	}

	return(aobj);
}

/* returns a json array object containing the matching servers.  This version
 * ignores the search string entirely. */
json_object *game_db_get_server_search_std(char *search) {

	sqlite3 *db;
	sqlite3_stmt *stmt=NULL;
	json_object *aobj=NULL;
	json_object *dobj=NULL;
	char *sqlstr=NULL;
	char *errmsg=NULL;
	int ret = SQLITE_OK;

	if ( (sqlite3_open(config->db_location, &db) != SQLITE_OK) ) {
		locid_debug(DEBUG_DB,NULL,"Ooops.  %s",sqlite3_errmsg(db));
		return(NULL);
	}

	/* run the query for the jobj. */
	sqlite3_free(sqlstr);
	sqlstr = sqlite3_mprintf(
		"SELECT JSON_OBJECT("
			"'name',NAME, "
			"'endpoint', ENDPOINT, "
			"'default_game', DEFAULT_GAME, "
			"'updated', UPDATED "
		") FROM ( "
			"SELECT DISTINCT "
				"g.NAME as NAME, "
				"DEFAULT_GAME, "
				"IIF( (UNIXEPOCH(CURRENT_TIMESTAMP)-UNIXEPOCH(GAME_UPDATED))/3600 <= %d ,1,0) "
					"as UPDATED, "
				"l.url as ENDPOINT "
			"FROM GAMEDB AS g "
			"LEFT JOIN ( "
				"SELECT "
					"GAME, MAX(PRIORITY), URL "
				"FROM LOCATORS "
				"WHERE STATUS NOT IN (%d,%d) "
				"GROUP BY GAME "
			") AS l on l.game == g.id "
			"WHERE "
				"(STATUS IS %d) "
			"GROUP BY g.ID "
			"ORDER BY "
				"DEFAULT_GAME DESC, "
				"UPDATED DESC, "
				// "(LAST_MSSP IS NULL) asc, "
				"LAST_CONNECTION DESC "
			"LIMIT 52"
		");",
		config->mssp_recently_updated,
		DBSTATUS_BANNED,
		DBSTATUS_REDACTED,
		DBSTATUS_APPROVED
	);

	if ( (sqlite3_prepare(db,sqlstr,-1,&stmt,NULL) != SQLITE_OK) ){
		goto cleanup;
	}

	aobj = json_object_new_array();

	while (sqlite3_step(stmt) == SQLITE_ROW) {
		dobj = json_tokener_parse((const char*)sqlite3_column_text(stmt, 0));
		json_object_array_add( aobj, dobj );
	}

	cleanup: {
		if(ret != SQLITE_OK) {
			locid_debug(DEBUG_DB,NULL,"Ooops, %s. sql='%s'",
				sqlite3_errmsg(db),
				sqlstr
			);
		}
		if(errmsg) sqlite3_free(errmsg);
		if(sqlstr) sqlite3_free(sqlstr);
		if(stmt) sqlite3_finalize(stmt);
		if(db) sqlite3_close(db);
	}

	return(aobj);
}


/* returns a diff between new and old that, if applied to new, would recreate
 * old */
json_object *game_db_mssp_delta(json_object *new, json_object *old) {
	
	json_object *delta=NULL;
	json_object *deleted = NULL;
	int delcount = 0;

	delta = json_object_new_object();
	
	if(!new || !old) {
		return(delta);
	}

	deleted = json_object_new_array();

	/* notice the double bracketing for keeping key and val scoped */
	{ json_object_object_foreach(new,key,val) {
		json_object *in_old = json_object_object_get(old,key);
		if(in_old) {
			char *n = json_object_get_string(in_old);
			char *o = json_object_get_string(val);
			if(strcmp(n,o)) {  /* if they are NOT equal */
				json_object_object_add(delta,key,json_object_get(in_old));
			}
		} else {
			json_object_array_add(deleted,json_object_new_string(key));
			delcount++;
		}
	} }

	/* notice the double bracketing for keeping key and val scoped */
	{ json_object_object_foreach(old,key,val) {
		json_object *in_new = json_object_object_get(new,key);
		if(!in_new) {
			json_object_object_add(delta,key,json_object_get(val));
		}
	} }

	if(delcount > 0) {
		json_object_object_add(delta,"delete",deleted);
	} else {
		json_object_put(deleted);
	}

	locid_debug(DEBUG_MSSP,NULL,"msspdelta is %s",
		json_object_to_json_string(delta)
	);

	return(delta);

}

/* get the most recent mssp data for gameid, as a json_object */
json_object *game_db_get_mssp(int gameid) {

	sqlite3 *db;
	sqlite3_stmt *stmt;
	json_object *jobj=NULL;
	char *sqlstr=NULL;
	int ret=0;

	if ( (sqlite3_open(config->db_location, &db) != SQLITE_OK) ) {
		locid_debug(DEBUG_DB,NULL,"Ooops.  %s",sqlite3_errmsg(db));
		return(0);
	}

	/* grab the most current saved mssp blob */
	sqlstr = sqlite3_mprintf(
		"SELECT MSSP FROM ("
			"SELECT MAX(CREATED), MSSP "
			"FROM MSSP "
			"WHERE GAME IS %d"
		");",
		gameid
	);

	if ( (sqlite3_prepare(db,sqlstr,-1,&stmt,NULL) != SQLITE_OK) ){
		locid_debug(DEBUG_DB,NULL,"Ooops.  %s",sqlite3_errmsg(db));
		sqlite3_free(sqlstr);
		sqlite3_close(db);
		return(0);
	}

	int row=0;
	while (sqlite3_step(stmt) != SQLITE_DONE) {
		locid_debug(DEBUG_DB,NULL,"%s",sqlite3_column_text(stmt, 0));
		if(sqlite3_column_text(stmt, 0)) {
			jobj = json_tokener_parse((const char*)sqlite3_column_text(stmt, 0));
		}
		break;
	}

	sqlite3_free(sqlstr);
	sqlite3_finalize(stmt);
	sqlite3_close(db);

	return(jobj);

}

/* return 1 if one of the important vars is updated, 0 otherwise */
int game_db_is_mssp_updated(json_object *new, json_object *old) {

	json_object *jobj=NULL;
	int ret=0;

	if(!old) {
		/* there was no mssp data saved. */
		locid_debug(DEBUG_MSSP,NULL,"No previous data =1");
		return(1);
	}

	gchar **fields = config->mssp_notable_fields;

	for(int i=0;fields[i];i++) {
		char *a = json_object_get_string(json_object_object_get(old,fields[i]));
		char *b = json_object_get_string(json_object_object_get(new,fields[i]));

		if( !a && !b ) continue;

		if( (!a || !b ) ||
			(strcmp(a,b) != 0)
		) {
			ret = 1;
			locid_debug(DEBUG_MSSP,NULL,
				"MSSP differed in %s, '%s'->'%s'",
				fields[i],a,b
			);
			/*break;*/ 
		}
	}

	locid_debug(DEBUG_MSSP,NULL," =%d",ret);

	return(ret);
	
}

void game_db_list(int approved) {

	sqlite3 *db;
	sqlite3_stmt *stmt;
	json_object *jobj=NULL;
	char *sqlstr;

	game_db_status_t filter;

	if(!config->db_inuse) { 
		fprintf(stderr,"No DB in use.\n");
		return;
	}

	if ( (sqlite3_open(config->db_location, &db) != SQLITE_OK) ) {
		locid_debug(DEBUG_DB,NULL,"Ooops.  %s",sqlite3_errmsg(db));
		return;
	}

	sqlstr = sqlite3_mprintf(
		"SELECT "
			"id,"
			"(select status from gamedbstatus where GAMEDBSTATUS.id = gamedb.status), "
			"HOST, "
			"COALESCE ( NAME, '' ) as NAME "
		"FROM GAMEDB "
			"WHERE "
			"status %s in (%d,%d)"
		";",
		(approved == 1)?"":"not",
		DBSTATUS_APPROVED,
		DBSTATUS_REDACTED
	);

	if ( (sqlite3_prepare(db,sqlstr,-1,&stmt,NULL) != SQLITE_OK) ){
		locid_debug(DEBUG_DB,NULL,"Ooops.  %s",sqlite3_errmsg(db));
		sqlite3_free(sqlstr);
		sqlite3_close(db);
		return;
	}

	fprintf(stdout,"%s\t%s\t%s\t%s\n",
		"ID",
		"Status  ",
		"Host",
		"Name"
	);
	fprintf(stdout,"-------------------------------------------------------\n");

	int row=0;
	while (sqlite3_step(stmt) != SQLITE_DONE) {
		int ssl = sqlite3_column_int(stmt,4);
		fprintf(stdout,"%d\t%s\t%s\t%s\n",
			sqlite3_column_int(stmt,0),
			sqlite3_column_text(stmt,1),
			sqlite3_column_text(stmt,2),
			sqlite3_column_text(stmt,3)
		);
		row++;
	}

	fprintf(stdout,"\nListed %d games.\n",row);

	sqlite3_free(sqlstr);
	sqlite3_finalize(stmt);
	sqlite3_close(db);

	return;
}

void game_db_list_down(void) {

	sqlite3 *db;
	sqlite3_stmt *stmt;
	json_object *jobj=NULL;
	char *sqlstr;

	game_db_status_t filter;

	int scan_down_after_s = config->scan_down * 60 * 60;

	if(!config->db_inuse) { 
		fprintf(stderr,"No DB in use.\n");
		return;
	}

	if ( (sqlite3_open(config->db_location, &db) != SQLITE_OK) ) {
		locid_debug(DEBUG_DB,NULL,"Ooops.  %s",sqlite3_errmsg(db));
		return;
	}

	sqlstr = sqlite3_mprintf(
		"SELECT "
			"id,"
			"COALESCE ( NAME, HOST ) as NAME, "
			"(unixepoch(CURRENT_TIMESTAMP) - unixepoch(coalesce(s.since,CURRENT_TIMESTAMP)) >= %d) as down, "
			"cast ((julianday(CURRENT_TIMESTAMP) - julianday(s.since)) as integer) as fordays, "
			"(g.last_connection is NOT NULL) as wasup "
		"FROM GAMEDB AS g "
		"INNER JOIN SCAN AS s ON g.id = s.game "
			"WHERE "
			"(g.status in (%d,%d)) "
			"AND "
			"(s.status is not %d) "
			"ORDER BY s.since"
		";",
		scan_down_after_s,
		DBSTATUS_APPROVED,
		DBSTATUS_NO_ANSWER,
		DBSTATUS_APPROVED
	);

	if ( (sqlite3_prepare(db,sqlstr,-1,&stmt,NULL) != SQLITE_OK) ){
		locid_debug(DEBUG_DB,NULL,"Ooops.  %s",sqlite3_errmsg(db));
		sqlite3_free(sqlstr);
		sqlite3_close(db);
		return;
	}

	fprintf(stdout,"%s\t%s %s\t%s\n",
		"ID",
		"Status   ",
		"Days",
		"Name"
	);
	fprintf(stdout,"-------------------------------------------------------\n");

	int row=0;
	while (sqlite3_step(stmt) != SQLITE_DONE) {
		char *infostr[] = {
			"Unlikely",
			"Never   ",
			"Down    ",
			"Offline "
		};

		int down = sqlite3_column_int(stmt,2);
		int wasup = sqlite3_column_int(stmt,4);

		fprintf(stdout,"%d\t%s %s %4d\t%s\n",
			sqlite3_column_int(stmt,0), /* id */
			(wasup==1)?"✔":"✘",
			(infostr[((wasup<<1)&0x2)+(down)]),
			sqlite3_column_int(stmt,3), /* days */
			sqlite3_column_text(stmt,1)/* name */
		);
		row++;
	}

	fprintf(stdout,"\nListed %d games.\n",row);

	sqlite3_free(sqlstr);
	sqlite3_finalize(stmt);
	sqlite3_close(db);

	return;
}


void game_db_list_info(int gameid) {

	sqlite3 *db;
	sqlite3_stmt *stmt;
	json_object *jobj=NULL;
	char *sqlstr=NULL;
	char *errmsg=NULL;
	int row, splashlen;
	char *lastsplash=NULL,*splash=NULL;
	int ret = SQLITE_OK;

	game_db_status_t filter;

	int scan_down_after_s = config->scan_down * 60 * 60;

	if(!config->db_inuse) { 
		fprintf(stderr,"No DB in use.\n");
		return;
	}

	if ( (sqlite3_open(config->db_location, &db) != SQLITE_OK) ) {
		locid_log("Ooops.  %s",sqlite3_errmsg(db));
		return;
	}

	/* get the greeting */
	sqlstr = sqlite3_mprintf(
		"SELECT "
			"lastscan, splash, length(splash) "
		"FROM GREETING "
		"WHERE game is %d "
		";",
		gameid
	);

	if ( (sqlite3_prepare(db,sqlstr,-1,&stmt,NULL) != SQLITE_OK) ) {
		goto cleanup;
	}
	while(sqlite3_step(stmt) != SQLITE_DONE) {
		lastsplash = strdup((const char*)sqlite3_column_text(stmt,0));
		splash = strdup((const char*)sqlite3_column_text(stmt,1));
		splashlen = sqlite3_column_int(stmt,2);
		break;
	}

	if(!lastsplash) {
		lastsplash = strdup("(Never)");
		splash = strdup("(No splash available)");
		splashlen = strlen(splash);
	}

	GString *splashed = strip_ansi(splash,1);
	fprintf(stdout,"%s\n\n",splashed->str);
	g_string_free(splashed,TRUE);
	fprintf(stdout,"Game ID: %d\n",gameid);

	sqlite3_free(sqlstr);
	sqlite3_finalize(stmt);
	stmt = NULL;

	sqlstr = sqlite3_mprintf(
		"SELECT "
			"COALESCE ( NAME, HOST ) as NAME, "
			"(select status from gamedbstatus where GAMEDBSTATUS.id = gamedb.status), "
			"cast ((julianday(CURRENT_TIMESTAMP) - julianday(coalesce(last_connection,0))) as integer) as fordays, "
			"date(created) "
		"FROM GAMEDB "
		"WHERE id is %d "
		";",
		gameid
	);
	if ( (sqlite3_prepare(db,sqlstr,-1,&stmt,NULL) != SQLITE_OK) ) {
		goto cleanup;
	}

	row=0;
	while (sqlite3_step(stmt) != SQLITE_DONE) {
		fprintf(stdout,"%15.15s: %s \n",
			"Host",
			sqlite3_column_text(stmt,0)	/* name */
		);
		fprintf(stdout,"%15.15s: %s\n",
			"Created",
			sqlite3_column_text(stmt,3)
		);
		fprintf(stdout,"%15.15s: %s\n",
			"Status",
			sqlite3_column_text(stmt,1)
		);
		int daysago = sqlite3_column_int(stmt,4);
		if(daysago > 365*30) {
			fprintf(stdout,"%15.15s: Never\n",
				"Last Played"
			);
		} else {
			fprintf(stdout,"%15.15s: %d days ago\n",
				"Last Played",
				sqlite3_column_int(stmt,2)
			);
		}
		row++;
	} 

	if(row == 0) {
		fprintf(stdout,"Not Found\n");
		goto cleanup;
	}

	sqlite3_free(sqlstr);
	sqlite3_finalize(stmt);
	stmt = NULL;

	/* print the endpoint data */
	sqlstr = sqlite3_mprintf(
		"SELECT "
			"URL, "
			"STATUS, "
			"(SELECT STATUS FROM GAMEDBSTATUS WHERE GAMEDBSTATUS.ID == LOCATORS.STATUS), "
			"ROWID "
		"FROM LOCATORS WHERE GAME IS %d "
		"ORDER BY PRIORITY DESC "
		";",
		gameid
	);
	if ( (sqlite3_prepare(db,sqlstr,-1,&stmt,NULL) != SQLITE_OK) ) {
		goto cleanup;
	}

	while (sqlite3_step(stmt) != SQLITE_DONE) {
		fprintf(stdout,"%15.15s: %s [%d.%d]%s",
			"Address",
			sqlite3_column_text(stmt,0),
			gameid,sqlite3_column_int(stmt,3),
			(sqlite3_column_int(stmt,1)==DBSTATUS_APPROVED)?"\n":""
		);
		if(sqlite3_column_int(stmt,1) != DBSTATUS_APPROVED) {
			fprintf(stdout," (%s)\n",
				sqlite3_column_text(stmt,2)
			);
		}
	} 
	sqlite3_free(sqlstr);
	sqlite3_finalize(stmt);
	stmt = NULL;

	/* print scan data */
	sqlstr = sqlite3_mprintf(
		"select "
			"cast ((julianday(CURRENT_TIMESTAMP) - julianday(coalesce(lastscan,0))) as integer), "
			"(select status from gamedbstatus where GAMEDBSTATUS.id = s.status), "
			"cast ((julianday(CURRENT_TIMESTAMP) - julianday(coalesce(since,0))) as integer), "
			"datetime(lastscan), "
			"datetime(since) "
		"FROM SCAN as s "
		"where s.game is %d",
		gameid
	);

	if ( (sqlite3_prepare(db,sqlstr,-1,&stmt,NULL) != SQLITE_OK) ) {
		goto cleanup;
	}

	row=0;
	while (sqlite3_step(stmt) != SQLITE_DONE) {
		if(sqlite3_column_text(stmt,0) == NULL) {
			break;
		}
		fprintf(stdout,"%15.15s: %s\n",
			"Last Scanned",
			sqlite3_column_text(stmt,3)
		);
		fprintf(stdout,"%15.15s: %s\n",
			"Scan Changed",
			sqlite3_column_text(stmt,4)
		);
		fprintf(stdout,"%15.15s: %s for %d days\n",
			"Scan Status",
			sqlite3_column_text(stmt,1),
			sqlite3_column_int(stmt,2)
		);
		row++;
	} 
	if(row == 0) {
		fprintf(stdout,"%15.15s: %s\n",
			"Last Scanned",
			"(never)"
		);
	}
	sqlite3_free(sqlstr);
	sqlite3_finalize(stmt);
	stmt = NULL;


	/* print mssp data */
	sqlstr = sqlite3_mprintf(
		"select "
			"MAX(m.created), "
			"json_extract(m.mssp,'$.NAME') as name, "
			"json_extract(m.mssp,'$.CONTACT') as contact, "
			"json_extract(m.mssp,'$.WEBSITE') as website, "
			"json_extract(m.mssp,'$.HOSTNAME') as hostname, "
			"json_extract(m.mssp,'$.PORT') as port, "
			"json_extract(m.mssp,'$.SSL') as ssl "
		"FROM MSSP as m "
		"where m.game is %d",
		gameid
	);

	if ( (sqlite3_prepare(db,sqlstr,-1,&stmt,NULL) != SQLITE_OK) ) {
		goto cleanup;
	}
	row=0;
	while (sqlite3_step(stmt) != SQLITE_DONE) {
		if(sqlite3_column_text(stmt,0) == NULL) {
			break;
		}
		fprintf(stdout,"%15.15s: %s\n",
			"MSSP NAME",
			sqlite3_column_text(stmt,1)
		);
		fprintf(stdout,"%15.15s: %s\n",
			"MSSP CONTACT",
			sqlite3_column_text(stmt,2)
		);
		fprintf(stdout,"%15.15s: %s\n",
			"MSSP WEBSITE",
			sqlite3_column_text(stmt,3)
		);
		fprintf(stdout,"%15.15s: %s\n",
			"MSSP HOSTNAME",
			sqlite3_column_text(stmt,4)
		);
		fprintf(stdout,"%15.15s: %s\n",
			"MSSP PORT",
			sqlite3_column_text(stmt,5)
		);
		fprintf(stdout,"%15.15s: %s\n",
			"MSSP SSL",
			sqlite3_column_text(stmt,6)
		);
		row++;
	}
	sqlite3_free(sqlstr);
	sqlstr = NULL;
	sqlite3_finalize(stmt);
	stmt = NULL;

	/* cleanup before leaving. */
	cleanup: {

		if(lastsplash) free(lastsplash);
		if(splash) free(splash);

		if(ret != SQLITE_OK) {
			locid_debug(DEBUG_DB,NULL,"Ooops, %s. sql='%s'",
				sqlite3_errmsg(db),
				sqlstr
			);
		}

		if(errmsg) sqlite3_free(errmsg);
		if(sqlstr) sqlite3_free(sqlstr);
		if(stmt) sqlite3_finalize(stmt);
		if(db) sqlite3_close(db);
	}

	fprintf(stdout,"\n");
	return;
}

void game_db_update(int id,int epid,game_db_status_t status) {

	sqlite3 *db;
	char *errmsg;
	char *sqlstr = NULL;
	int ret;

	if(!config->db_inuse) { 
		fprintf(stderr,"No DB in use.\n");
		return;
	}

	if ( (ret=sqlite3_open(config->db_location, &db)) != SQLITE_OK ) {
		locid_info(NULL,"Ooops.  %s",sqlite3_errmsg(db));
		return;
	}

	/* it was a deletion request. */

	if(status == DBSTATUS_NULL) {
		if(id > 0 && epid == -1) {
			/* delete the whole game */
			if(game_db_delete_game_id(id) == SQLITE_OK) {
				fprintf(stdout,"Deleted [%d]\n",id);
				return;
			}
		} else if(id > 0 && epid > 0) {
			/* delete just the endpoint */
			if(game_db_delete_endpoint_id(epid) == SQLITE_OK) {
				fprintf(stdout,"Deleted [%d.%d]\n",id,epid);
				return;
			}
		}
		fprintf(stdout,"There was a problem deleting.  Enable debug for more info.\n");
		return;
	} 

	/* its a status update. */
	if( (id >= 0) && (epid == -1) ) {
		/* update the gamedb entry only. */
		sqlstr = sqlite3_mprintf(
			"UPDATE GAMEDB SET "
				"status = %d "
				"WHERE ID IS %d "
			";",
			status, id
		);
	} else { 
		/* update the epid entry only. */
		sqlstr = sqlite3_mprintf(
			"UPDATE LOCATORS SET "
				"status = %d "
				"WHERE ROWID IS %d "
			";",
			status, epid
		);
	}

	if ( (ret=sqlite3_exec(db, sqlstr, NULL, NULL, &errmsg)) != SQLITE_OK ) {
		locid_info(NULL,"Ooops.  %s",sqlite3_errmsg(db));
		if(errmsg) sqlite3_free(errmsg);
	} 
	sqlite3_close(db);

	if(epid != -1) {
		fprintf(stdout,"Updated [%d.%d]\n",id,epid);
	} else {
		fprintf(stdout,"Updated [%d]\n",id);
	}
	
	return;
}

/* returns the integer version of the db file. */
int game_db_get_version(void) {

	sqlite3 *db;
	sqlite3_stmt *stmt;
	json_object *jobj=NULL;
	char *sqlstr;

	if ( (sqlite3_open(config->db_location, &db) != SQLITE_OK) ) {
		locid_debug(DEBUG_DB,NULL,"Ooops.  %s",sqlite3_errmsg(db));
		return(0);
	}

	sqlstr = sqlite3_mprintf(
		"SELECT max(VERSION) FROM DBVERSION;"
	);

	if ( (sqlite3_prepare(db,sqlstr,-1,&stmt,NULL) != SQLITE_OK) ){
		locid_debug(DEBUG_DB,NULL,"Ooops.  %s",sqlite3_errmsg(db));
		sqlite3_free(sqlstr);
		sqlite3_close(db);
		return(0);
	}

	sqlite3_step(stmt);
	int dbversion = sqlite3_column_int(stmt,0);

	sqlite3_free(sqlstr);
	sqlite3_finalize(stmt);
	sqlite3_close(db);

	return(dbversion);
}


/* based on config and game db id.  returns 1 if connection should probe, 0 if
 * the mssp request can be supressed.  */
int game_db_should_request_mssp(int gameid) {

	sqlite3 *db;
	sqlite3_stmt *stmt;
	char *sqlstr;
	int lastmssp = 0;
	int ret = 1;
	int crawl_delay=0;

	/* if the db isn't in use, grab the mssp because we have no lasting memory
	 * of it.  The data can still be used to display 'About Game' information to
	 * the client. */
	if(!config->db_inuse) { 
		return(1);
	}

	/* if the configured crawl delay is 0, then always request.  No more work
	 * is required.*/
	if((config->mssp_crawl_delay) <= 0) {
		return(1);
	}

	if ( (sqlite3_open(config->db_location, &db) != SQLITE_OK) ) {
		locid_debug(DEBUG_DB,NULL,"Ooops.  %s",sqlite3_errmsg(db));
		return(1); /* Doh, no memory of it.  grab it. */
	}

	/* From this point on, don't simply return without cleanup! Set the ret
	 * value as needed, and fall through.*/
	ret = 1;  /* 1 is to request. */

	sqlstr = sqlite3_mprintf(
		"SELECT unixepoch(LAST_MSSP) from GAMEDB "
		"WHERE ID IS %d;",
		gameid
	);

	/* fetch the lastmssp time stamp. */
	if ( (sqlite3_prepare(db,sqlstr,-1,&stmt,NULL) == SQLITE_OK) ){
		while (sqlite3_step(stmt) == SQLITE_ROW) {	
			lastmssp = sqlite3_column_int(stmt,0);
		}
		sqlite3_finalize(stmt);
	}

	if(lastmssp > 0) {
		/* if you want to respect the server's preferred 'CRAWL DELAY', you can
		 * check for that here with another db lookup, and update craw_delay to
		 * the larger of our config and the game's preference  However, there
		 * are so few servers that have any preference larger than 1 that I'm
		 * not implementing it yet. */
		crawl_delay = config->mssp_crawl_delay;

		int now = time(0);
		int age = (now - lastmssp)/3600;
		if( age < crawl_delay) {
			locid_debug(DEBUG_MSSP,NULL,
				"Data is fresh for %d more hours.",
				crawl_delay-age
			);
			ret = 0; /* No need to request, the data is fresh enough! */
		}
	} else {
		ret = 1; /* no data, so request it. */
	}

	/* cleanup: */
	sqlite3_free(sqlstr);
	sqlite3_close(db);
	return(ret);

}

int game_db_clear_telopts(proxy_conn_t *pc, int gameid) {
	
	char *sqlstr;
	int ret;

	sqlstr = sqlite3_mprintf(
		"DELETE FROM TELOPTS WHERE "
			"GAME is %d "
		";",
		gameid
	);
	ret = game_db_exec(pc,sqlstr);
	sqlite3_free(sqlstr);
	return(ret);
}


int game_db_update_telopt(proxy_conn_t *pc, int gameid, uint8_t telopt, int us, int them) {

	char *sqlstr;
	int ret;

	sqlstr = sqlite3_mprintf(
		"INSERT INTO TELOPTS "
			"(GAME,TELOPT,US,THEM) "
			"VALUES (%d,%d,%d,%d) "
		";",
		gameid,
		telopt,
		us,
		them
	);
	ret = game_db_exec(pc,sqlstr);
	sqlite3_free(sqlstr);
	return(ret);
}

void game_db_update_telopt_names(void) {

	sqlite3 *db;
	char *sqlstr;
	char *errmsg;
	int ret;

	if ( (ret=sqlite3_open(config->db_location, &db)) != SQLITE_OK ) {
		locid_debug(DEBUG_DB,0,"Ooops.  %s",sqlite3_errmsg(db));
		return;
	}

	for(int i=0;i<=255;i++) {
		sqlstr = sqlite3_mprintf(
			"INSERT INTO TELOPT_NAMES"
				"(TELOPT, NAME) "
				"VALUES (%d,%Q) "
				"ON CONFLICT(TELOPT) DO UPDATE SET NAME=excluded.name "
			";",
			i,
			telopt_name(i)
		);
		if ( (ret=sqlite3_exec(db, sqlstr, NULL, NULL, &errmsg)) != SQLITE_OK ) {
			locid_debug(DEBUG_DB,0,"Ooops. '%s' -> %s",sqlstr, errmsg);
			if(errmsg) sqlite3_free(errmsg);
		}
		sqlite3_free(sqlstr);
	}
	sqlite3_close(db);
}

/* return the length of the ansi control sequence begining at in */
int ansi_seqlen(char *in)
{
	char *c = in;

	if (*c == 0x1B) {
		c++;
		if (*c == 0x00) {
			return (c - in);
		} else if (*c == '[') {	/* CSI is ESC [ */
			/* skip over 0-9 and :-? */
			for (c++; (*c && ((*c >= 0x30) && (*c <= 0x3F))); c++) ;
			/* there should always be command byte to consume. */
			if (*c)
				c++;
			return (c - in);
		} else if (*c == ']') {	/* OSC is ESC ] */
			for (c++; (*c); c++) {
				/* skip bytes until ST = ESC \ or BEL is seen */
				if ((*c == 0x1B) && (*(c + 1) == '\\')) {
					c += 2;
					return (c - in);
				} else if ((*c == 0x07)) {	/* BEL */
					c++;
					return (c - in);
				}
			}
		}
	}
	return (c - in);
}

char *skip_ansi_seqs(char *in)
{
	int seqlen;
	while ((seqlen = ansi_seqlen(in))) {
		in += seqlen;
	}
	return (in);
}

/* returns a Gstring with most terminal sequences filtered out, for display in
 * shell output. returned data is owned by caller. */
GString *strip_ansi(char *in, int keepcolor) {
	
	GString *out = g_string_new(NULL);

	char *s = in;
	char *eos = s;
	int seqlen = 0;

	while(*s) {
		if( (seqlen = ansi_seqlen(s)) ) {
			if(keepcolor && *(s+seqlen-1)=='m') {
				out = g_string_append_len(out,s,seqlen);
			}
			s+=seqlen;
		} else {
			out = g_string_append_len(out,s,1);
			s++;
		}
	}
	return(out);
}

/* remove game id and associated data from the db. */
int game_db_delete_game_id(int id) {

	char *sqlstr=NULL;
	int ret;

	sqlstr = sqlite3_mprintf(
		"BEGIN; "
		"DELETE FROM MSSP WHERE GAME IS %d; "
		"DELETE FROM MSSP_HISTORY WHERE GAME IS %d; "
		"DELETE FROM GREETING WHERE GAME IS %d; "
		"DELETE FROM TELOPTS WHERE GAME IS %d; "
		"DELETE FROM SCAN WHERE GAME IS %d; "
		"DELETE FROM LOCATORS WHERE GAME IS %d; "
		"DELETE FROM GAMEDB WHERE ID IS %d; "
		"COMMIT; ",
		id,id,id,id,id,id
	);

	ret = game_db_exec(0,sqlstr);
	sqlite3_free(sqlstr);
	if(ret != SQLITE_OK) return(ret);

	return(ret);

}

/* remove endpoint id and associated data from the db. */
int game_db_delete_endpoint_id(int epid) {

	char *sqlstr=NULL;
	int ret;

	sqlstr = sqlite3_mprintf(
		"DELETE FROM LOCATORS WHERE ROWID IS %d; ",
		epid
	);

	ret = game_db_exec(0,sqlstr);
	sqlite3_free(sqlstr);
	if(ret != SQLITE_OK) return(ret);

	return(ret);

}

/* Add an endpoint into the db. If a gameid is non-null, and *gameid is
 * non-negative, that gameid will be used for the entry.  Otherwise, a new
 * gamedb entry is created from the request.  If the location of gameid is
 * non-null, it will be updated with the new gameid.  The function returns a
 * SQLSTATUS code. */
int game_db_add_endpoint( endpoint_req_t *req, int dbstatus, char *source, int *gameidLoc) {

	sqlite3 *db=NULL;
	sqlite3_stmt *stmt=NULL;
	char *sqlstr=NULL;
	char *errmsg=NULL;
	int ret;
	int gameid=-1;

	ret = sqlite3_open(config->db_location, &db);
	if ( ret != SQLITE_OK ) {
		locid_debug(DEBUG_DB,NULL,"Open. %s",sqlite3_errmsg(db));
		return(ret);
	}

	if(!source) {
		source = "Internal";
	}

	/* being done as one big transaction to keep the tables consistent. */
	sqlstr = sqlite3_mprintf("BEGIN TRANSACTION;");
	ret=sqlite3_exec(db, sqlstr, NULL, NULL, &errmsg);
	if ( ret != SQLITE_OK ) goto cleanup;

	if(gameidLoc && (*gameidLoc >= 0)) {
		gameid = *gameidLoc;
	}

	if(gameid < 0) {
		/* create new game entry */
		sqlite3_free(sqlstr);
		sqlstr = sqlite3_mprintf(
			"INSERT INTO "
				"GAMEDB (host,status) "
				"VALUES (%Q,%d) "
			"RETURNING ID "
			";",
			req->host,
			dbstatus
		);
		if ( (sqlite3_prepare(db,sqlstr,-1,&stmt,NULL) != SQLITE_OK) ){
			goto cleanup;
		}
		sqlite3_step(stmt);
		gameid = sqlite3_column_int(stmt,0);
		sqlite3_finalize(stmt);
		stmt = NULL;
	} 

	/* insert the locator */
	sqlite3_free(sqlstr);
	sqlstr = sqlite3_mprintf(
		"INSERT INTO LOCATORS (GAME,STATUS,PRIORITY,URL,SUGGESTED_BY) "
			"VALUES (%d, %d, %d, %Q, %Q) "
		";",
		gameid,
		dbstatus,
		req->priority,
		req->url,
		source
	);
	ret=sqlite3_exec(db, sqlstr, NULL, NULL, &errmsg);
	if ( ret != SQLITE_OK ) goto cleanup;

	/* and make it so. */
	sqlite3_free(sqlstr);
	sqlstr = sqlite3_mprintf("COMMIT;");
	ret=sqlite3_exec(db, sqlstr, NULL, NULL, &errmsg);
	if ( ret != SQLITE_OK ) goto cleanup;

	cleanup: {
		if(ret != SQLITE_OK) {
			locid_debug(DEBUG_DB,NULL,"Ooops, %s. sql='%s'",
				sqlite3_errmsg(db),
				sqlstr
			);
		}
		if(errmsg) sqlite3_free(errmsg);
		if(sqlstr) sqlite3_free(sqlstr);
		if(stmt) sqlite3_finalize(stmt);
		if(db) sqlite3_close(db);
	}

	if(gameidLoc) {
		*gameidLoc = gameid;
	}

	return(ret);

}

/* return json_obj * to next item in j, or NULL when done. idx must be 0 on
 * first call, and is incremented each call. */
json_object *loci_json_iter(json_object *j, int *idx) {
	
	if(!(j&&idx)) return(NULL);

	if(json_object_get_type(j) == json_type_array) {
		int len = json_object_array_length(j);
		if(*idx >= len) return(NULL);
		*idx = *idx + 1;
		return(json_object_array_get_idx(j, *idx-1));
	} else {
		if(*idx > 0) return(NULL);
		*idx = *idx + 1;
		return(j);
	}
}

/* parse the game/epids out of arg, and perform the requested move. */
void game_db_move(char *arg) {

	char *arg2 = NULL;
	char *errmsg=NULL;
	char *sqlstr=NULL;
	int dst_id = -1;
	int ret = SQLITE_OK;
	int src_epid = -1;
	int src_id = -1;
	sqlite3 *db;
	sqlite3_stmt *stmt=NULL;

	if( parseidarg(arg,&src_id,&src_epid) == 0 ) {	
		fprintf(stderr,"The source argument has to be a game id like '1', or an endpoint id like '1.2'\n");
		return;
	}

	if( (arg2 = strchr(arg,',')) ) {
		if( parseidarg(arg2+1,&dst_id,NULL) != 1 ) {	
			fprintf(stderr,"The destination argument has to be a single game id.\n");
			return;
		}
	} else {
		fprintf(stderr,"The merge ids should be seperated with a ',' ex: '1,2.8' \n");
		return;
	}

	/* ok, we've got our arguments parsed, lets do this. */
	
	if ( (sqlite3_open(config->db_location, &db) != SQLITE_OK) ) {
		locid_debug(DEBUG_DB,NULL,"Ooops.  %s",sqlite3_errmsg(db));
		return;
	}

	/* update the locators as requested. */
	if(src_epid == -1) {
		sqlstr = sqlite3_mprintf(
			"BEGIN TRANSACTION; "
			"UPDATE LOCATORS SET GAME = %d "
				"WHERE GAME IS %d; "
			"DELETE FROM LOCATORS "
				"WHERE GAME IS %d; "
			"COMMIT; ",
			dst_id,
			src_id,
			src_id
		);
		ret=sqlite3_exec(db, sqlstr, NULL, NULL, &errmsg);
		if ( ret != SQLITE_OK ) goto cleanup;
		fprintf(stderr,"Moved all endpoints from [%d] into [%d]\n",
			src_id,
			dst_id
		);
	} else {
		sqlstr = sqlite3_mprintf(
			"BEGIN TRANSACTION; "
			"UPDATE LOCATORS SET GAME = %d "
				"WHERE GAME IS %d AND ROWID IS %d; "
			"DELETE FROM LOCATORS "
				"WHERE GAME IS %d AND ROWID IS %d; "
			"COMMIT; ",
			dst_id,
			src_id,src_epid,
			src_id,src_epid
		);
		ret=sqlite3_exec(db, sqlstr, NULL, NULL, &errmsg);
		if ( ret != SQLITE_OK ) goto cleanup;
		fprintf(stderr,"Moved endpoint [%d.%d] into [%d]\n",
			src_id,src_epid,
			dst_id
		);
	}
	/* this should really only be displayed if src has no more endpoints, but
	 * its a good reminder regardless. */
	fprintf(stderr,"(Consider deleting [%d] with the -D option)\n",
		src_id
	);

	cleanup: {
		if(ret != SQLITE_OK) {
			locid_debug(DEBUG_DB,NULL,"Ooops, %s. sql='%s'",
				sqlite3_errmsg(db),
				sqlstr
			);
		}
		if(errmsg) sqlite3_free(errmsg);
		if(sqlstr) sqlite3_free(sqlstr);
		if(stmt) sqlite3_finalize(stmt);
		if(db) sqlite3_close(db);
	}

	return;
}

int game_db_get_notable_count(int gameid, int intervalsec) {

	sqlite3 *db;
	sqlite3_stmt *stmt;
	json_object *jobj=NULL;
	char *sqlstr;
	int notable = 0;

	game_db_status_t filter;

	if(!config->db_inuse) { 
		return(notable);
	}

	if ( (sqlite3_open(config->db_location, &db) != SQLITE_OK) ) {
		locid_debug(DEBUG_DB,NULL,"Ooops.  %s",sqlite3_errmsg(db));
		return(notable);
	}

	sqlstr = sqlite3_mprintf(
		"SELECT SUM(NOTABLE) FROM MSSP_HISTORY "
			"WHERE GAME = %d AND "
			"unixepoch(CREATED) > (unixepoch('now')-(%d)) "
		";",
		gameid,
		intervalsec
	);

	if ( (sqlite3_prepare(db,sqlstr,-1,&stmt,NULL) != SQLITE_OK) ){
		locid_debug(DEBUG_DB,NULL,"Ooops.  %s",sqlite3_errmsg(db));
		sqlite3_free(sqlstr);
		sqlite3_close(db);
		return(notable);
	}

	if(sqlite3_step(stmt) == SQLITE_ROW) {
		notable = sqlite3_column_int(stmt,0);
	}
	sqlite3_free(sqlstr);
	sqlite3_finalize(stmt);
	sqlite3_close(db);

	return(notable);
}
