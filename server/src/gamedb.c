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
int database_version = 260202;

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
		"NAME TEXT, "
		"HOST TEXT NOT NULL, "
		"PORT INTEGER NOT NULL, "
		"SSL INTEGER NOT NULL, "
		"DEFAULT_GAME INTEGER NOT NULL DEFAULT 0, "
		"STATUS INTEGER, "
		"CREATED DATETIME NOT NULL DEFAULT CURRENT_TIMESTAMP, "
		"LAST_CONNECTION DATETIME, "
		"LAST_MSSP DATETIME, "
		"GAME_UPDATED DATETIME, "
		"WEBSITE TEXT, "
		"ICON TEXT, "
		"SUGGESTED_BY TEXT, "
		"UNIQUE (HOST, PORT, SSL), "
		"FOREIGN KEY(STATUS) REFERENCES GAMEDBSTATUS(ID) "
	");"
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
	;

/* local function declarations */
int game_db_port_is_banned(int port);
int game_db_exec(proxy_conn_t *pc,char *sqlstr);
int game_db_is_mssp_updated(proxy_conn_t *pc);
GString *strip_ansi(char *in, int keepcolor);

/* Creates a new DB if configured one can't be opened. */
int game_db_init(char *filename) {

	sqlite3 *db;
	sqlite3_stmt *stmt;
	char *sqlstr;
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

	/* insert the default game from the config file. */
	sqlstr = sqlite3_mprintf(
		"INSERT INTO \
			GAMEDB (host,port,ssl,name,default_game,status) \
			VALUES (%Q,%d,%d,%Q,%d,%d) \
		;",
		config->game_host,
		config->game_port,
		config->game_usessl,
		config->game_name,
		1,  /* this IS a default game. */
		DBSTATUS_APPROVED /* ...and is pre-approved. */
	);
			
	if ( (sqlite3_exec(db, sqlstr, NULL, NULL, &errmsg)) != SQLITE_OK ) {
		locid_debug(DEBUG_DB,NULL,"Ooops. %s",errmsg);
		if(errmsg) sqlite3_free(errmsg);
		sqlite3_free(sqlstr);
		sqlite3_close(db);
		return(0);
	}

	sqlite3_free(sqlstr);
	sqlite3_close(db);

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

/* return a jobj from db if host and port exist in it.  This is the format used
 * by pc->game_db_entry! */
json_object *game_db_gamelookup(char *host, int port, int ssl) {

	sqlite3 *db;
	sqlite3_stmt *stmt;
	json_object *jobj=NULL;
	char *sqlstr;

	if(!config->db_inuse) { 
		return(NULL);
	}

	/* host should already have been validated, but this is important enough to
	 * check again, because it is going into a sql statement as a string. */
	if( !hostname_looks_valid(host) ) {
		return(NULL);
	}

	if ( (sqlite3_open(config->db_location, &db) != SQLITE_OK) ) {
		locid_debug(DEBUG_DB,NULL,"Ooops.  %s",sqlite3_errmsg(db));
		return(NULL);
	}
	sqlstr = sqlite3_mprintf(
		"SELECT DISTINCT JSON_OBJECT( "
			"'id',ID, "
			"'host',HOST,'port',PORT,'ssl',SSL, "
			"'default_game',default_game, "
			"'icon',ICON, "
			"'status',STATUS "
		") FROM ( "
			"select "
				"g.id, "
				"host,port,ssl, "
				"default_game, "
				"g.ICON,"
				"status "
			"FROM GAMEDB as g "
			"WHERE "
				"HOST IS %Q COLLATE NOCASE AND "
				"PORT IS %d AND "
				"SSL IS %d "
		") "
		"WHERE STATUS IS NOT NULL;",
		host,port,ssl
	);

	if ( (sqlite3_prepare(db,sqlstr,-1,&stmt,NULL) != SQLITE_OK) ){
		locid_debug(DEBUG_DB,NULL,"Ooops.  %s",sqlite3_errmsg(db));
		sqlite3_free(sqlstr);
		sqlite3_close(db);
		return(NULL);
	}

	int row=0;
	while (sqlite3_step(stmt) != SQLITE_DONE) {
		locid_debug(DEBUG_DB,NULL,"Row %d, has %d columns",
			row,
			sqlite3_column_count(stmt)
		);
		locid_debug(DEBUG_DB,NULL,"%s",sqlite3_column_text(stmt, 0));
		jobj = json_tokener_parse((const char*)sqlite3_column_text(stmt, 0));
	}

	sqlite3_free(sqlstr);
	sqlite3_finalize(stmt);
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

/* returns 1 if ok to connect to, 0 otherwise. */
int game_db_suggest(proxy_conn_t *pc, char *host, int port, int ssl) {

	sqlite3 *db;
	sqlite3_stmt *stmt;
	char *sqlstr;
	char *errmsg;
	json_object *jobj=NULL;
	json_object *lookup=NULL;
	int dbstatus;
	int retstatus;
	int do_not_save = 0;

	/* downcase the hostname. */
	for(char *c=host;*c;c++) {
		*c = tolower(*c);
	}

	locid_info(pc,"Client requests connection to '%s' port %d%s.",
		host,port,
		(ssl)?" SSL":""
	);

	/* host should already have been validated, but this is important enough to
	 * check again, because it is going into a sql statement as a string. */
	
	if( (!hostname_looks_valid(host) ) ||
		((port < 0) || (port > 65535))
	) {
		/* this also means we aren't going to save the hostname in the db for
		 * posterity, or try looking it up in the db.  Who knows what kind of
		 * garbage it contains? */
		locid_debug(DEBUG_DB,NULL,"The hostname '%s' port %d doesn't look valid.",host,port);
		return(DBSTATUS_BANNED);
	}

	/* if the db is in use and contains this host and port, lets respect that
	 * decision.  */
	if(config->db_inuse) { 
		if( (lookup=game_db_gamelookup(host,port,ssl)) ) {
			dbstatus = json_object_get_int(json_object_object_get(lookup,"status"));
			json_object_put(lookup);
			/* if its in the database, return its status with no other checks.*/
			return(dbstatus);
		} else {
			locid_debug(DEBUG_DB,NULL,"%s %d is a new db entry.",host,port);
		}
	}

	/* lets take the default for new suggestions. */
	dbstatus = config->db_suggestions;
	if (dbstatus == DBSTATUS_BANNED) {
		/* corresponds to suggestions being neither "open" nor "queued" i.e.
		 * "closed"*/
		locid_debug(DEBUG_DB,NULL,"Configuration suggestions ",host);
		do_not_save = 1;
	}
	
	if(game_db_port_is_banned(port)) {
		/* if the port is on the banned list, save this request to the db for
		 * posterity as banned */
		dbstatus = DBSTATUS_BANNED;
	} 

	if( (!config->db_allow_numeric_ip) && hostname_looks_numeric(host)) {
		/* This could be made into a configuration option too, but for now,
		 * disallow numeric ip address hostnames.  Save them in the db for
		 * posterity as banned and return banned. */
		dbstatus = DBSTATUS_BANNED;
	} 

	/* if there's a protocol check that still needs doing , indicate that. */
	if( (dbstatus == DBSTATUS_APPROVED) && (config->db_min_protocol > 0)) {
		dbstatus = DBSTATUS_NOT_CHECKED;
	}

	/* update the db. */
	if(config->db_inuse && !do_not_save) { 

		if ( (sqlite3_open(config->db_location, &db) != SQLITE_OK) ) {
			locid_debug(DEBUG_DB,NULL,"Ooops.  %s",sqlite3_errmsg(db));
			return(DBSTATUS_BANNED);
		}

		sqlstr = sqlite3_mprintf(
			"INSERT INTO \
				GAMEDB (suggested_by,host,port,ssl,status) \
				VALUES (%Q,%Q,%d,%d,%d) \
			;",
			loci_get_client_hostname(pc),
			host,port,ssl,
			dbstatus
		);
				
		if ( (sqlite3_exec(db, sqlstr, NULL, NULL, &errmsg)) != SQLITE_OK ) {
			locid_debug(DEBUG_DB,NULL,"Ooops. %s",errmsg);
			if(errmsg) sqlite3_free(errmsg);
			sqlite3_free(sqlstr);
			sqlite3_close(db);
			return(DBSTATUS_BANNED);
		}

		sqlite3_free(sqlstr);
		sqlite3_close(db);
	}

	/* and give an answer. */
	return(dbstatus);

}

/* zero on success, non zero on error. */
int game_db_update_status(proxy_conn_t *pc,int dbstatus) {

	char *sqlstr=NULL;
	int id = json_object_get_int(json_object_object_get(pc->game_db_entry,"id"));

	if(id == 0) return(-1);

	sqlstr = sqlite3_mprintf(
		"UPDATE GAMEDB \
			SET STATUS = %d \
			WHERE \
			ID IS %d \
		;",
		dbstatus,id
	);

	int ret = game_db_exec(pc,sqlstr);
	sqlite3_free(sqlstr);
	return(ret);

}

/* zero on success, non zero on error. */
int game_db_update_lastconnection(proxy_conn_t *pc) {

	char *sqlstr=NULL;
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

	int ret = game_db_exec(pc,sqlstr);
	sqlite3_free(sqlstr);
	return(ret);

}

/* returns 0 on success (SQLITE_OK).  Non-zero on error.*/
int game_db_exec(proxy_conn_t *pc,char *sqlstr) {

	sqlite3 *db;
	char *errmsg;
	int ret;
	int id;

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

	char *sqlstr=NULL;
	int ret;
	int id = json_object_get_int(json_object_object_get(pc->game_db_entry,"id"));

	//if(id == 0) return(-1);

	/* Check updated status before replacing the db's most recent mssp.  Its
	 * just easier to get at the most recent one before replacing it. :) */
	int updated = game_db_is_mssp_updated(pc);

	/* Regardless of update status, store the current MSSP data.  The update
	 * status only triggers on certain fields, and it ignores others, like
	 * PLAYER count for example.  I want to keep all of the mssp data for
	 * posterity in case I decide to do something else with it later.
	 * (Although probably not with PLAYER count, because it is a misleading
	 * stat and is commonly manipulated. */
	sqlstr = sqlite3_mprintf(
		"INSERT INTO MSSP "
			"(GAME,MSSP) "
			"VALUES (%d,%Q) "
		";",
		id,
		json_object_to_json_string(pc->mssp)
	);
	ret = game_db_exec(pc,sqlstr);
	sqlite3_free(sqlstr);
	if(ret != SQLITE_OK) return(ret);

	/* Update the game entry with the date (for easy lookup later.) */
	sqlstr = sqlite3_mprintf(
		"UPDATE GAMEDB SET "
			"LAST_MSSP = CURRENT_TIMESTAMP "
			"WHERE ID IS %d "
		";",
		id
	);
	ret = game_db_exec(pc,sqlstr);
	sqlite3_free(sqlstr);
	if(ret != SQLITE_OK) return(ret);

	/* Update the game entry with the date (for fast lookup later.) */
	if(updated) {
		sqlstr = sqlite3_mprintf(
			"UPDATE GAMEDB SET "
				"GAME_UPDATED = CURRENT_TIMESTAMP "
				"WHERE ID IS %d "
			";",
			id
		);
		ret = game_db_exec(pc,sqlstr);
		sqlite3_free(sqlstr);
		if(ret != SQLITE_OK) return(ret);
	}

	const char *icon = json_object_get_string(
		json_object_object_get(pc->mssp,"ICON")
	);
	const char *website = json_object_get_string(
		json_object_object_get(pc->mssp,"WEBSITE")
	);
	const char *name = json_object_get_string(
		json_object_object_get(pc->mssp,"NAME")
	);
	sqlstr = sqlite3_mprintf(
		"UPDATE GAMEDB SET "
			"ICON = %Q, "
			"WEBSITE = %Q, "
			"NAME = %Q "
			"WHERE ID IS %d "
		";",
		icon,website,name,
		id
	);
	ret = game_db_exec(pc,sqlstr);
	sqlite3_free(sqlstr);
	if(ret != SQLITE_OK) {
		locid_debug(DEBUG_DB,NULL,"Ooops.");
	}

	return(ret);

}

int game_db_get_status(proxy_conn_t *pc) {
	return(json_object_get_int(json_object_object_get(pc->game_db_entry,"status")));
}

int game_db_get_default_game(proxy_conn_t *pc) {
	return(json_object_get_int(json_object_object_get(pc->game_db_entry,"default_game")));
}

/* return a jobj from db showing sorted list of playable games. */
json_object *game_db_get_server_list(void) {

	sqlite3 *db;
	sqlite3_stmt *stmt;
	json_object *jobj=NULL;
	json_object *sobj=NULL;
	json_object *aobj=NULL;
	json_object *dobj=NULL;
	char *sqlstr;

	if(!config->db_inuse) { 
		
		jobj = json_object_new_object();
		aobj = json_object_new_array();
		json_object_object_add(jobj, "servers", aobj);
		dobj = json_object_new_object();

		json_object_object_add(dobj, "name",	
			json_object_new_string(config->game_name)
		);
		json_object_object_add(dobj, "host",
			json_object_new_string(config->game_host)
		);
		json_object_object_add(dobj, "port",
			json_object_new_int(config->game_port)
		);
		json_object_object_add(dobj, "ssl",
			json_object_new_int(config->game_usessl)
		);
		json_object_object_add(dobj, "default_game",
			json_object_new_int(1)
		);
		json_object_array_add( aobj, dobj );
	} else {
		if ( (sqlite3_open(config->db_location, &db) != SQLITE_OK) ) {
			locid_debug(DEBUG_DB,NULL,"Ooops.  %s",sqlite3_errmsg(db));
			return(NULL);
		}

		sqlstr = sqlite3_mprintf(
			"SELECT JSON_OBJECT("
				"'name',NAME, "
				"'host',HOST, "
				"'port',PORT, "
				"'ssl', SSL, "
				"'default_game', DEFAULT_GAME, "
				"'updated', UPDATED "
			") FROM ( "
				"SELECT "
					"g.NAME as NAME, "
					"HOST, "
					"PORT, "
					"SSL, "
					"DEFAULT_GAME, "
					"IIF( (UNIXEPOCH(CURRENT_TIMESTAMP)-UNIXEPOCH(GAME_UPDATED))/3600 <= %d ,1,0) "
						"as UPDATED "
				"FROM GAMEDB AS g "
				"WHERE "
					"(STATUS IS %d) "
				"GROUP BY g.ID "
				"ORDER BY "
					"DEFAULT_GAME DESC, "
					"UPDATED DESC, "
					"(LAST_MSSP IS NULL) asc, "
					"LAST_CONNECTION DESC "
				"LIMIT 52"
			");",
			config->mssp_recently_updated,
			DBSTATUS_APPROVED
		);

		if ( (sqlite3_prepare(db,sqlstr,-1,&stmt,NULL) != SQLITE_OK) ){
			locid_debug(DEBUG_DB,NULL,"Ooops.  %s",sqlite3_errmsg(db));
			sqlite3_free(sqlstr);
			sqlite3_close(db);
			return(NULL);
		}

		jobj = json_object_new_object();
		aobj = json_object_new_array();
		json_object_object_add(jobj, "servers", aobj);

		while (sqlite3_step(stmt) != SQLITE_DONE) {
			dobj = json_tokener_parse((const char*)sqlite3_column_text(stmt, 0));
			/* since this is going over the network, remove any zero or null fields. */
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

			json_object_array_add( aobj, dobj );
		}

		locid_debug(DEBUG_DB,NULL,json_object_to_json_string(jobj));

		sqlite3_free(sqlstr);
		sqlite3_finalize(stmt);
		sqlite3_close(db);
	}

	dobj = json_object_new_object();
	json_object_object_add(jobj, "suggestions",	
		json_object_new_int(
			(config->db_suggestions==DBSTATUS_BANNED)?0:1
		)
	);

	return(jobj);
}

/* return 1 if one of the important vars is updated, 0 otherwise */
int game_db_is_mssp_updated(proxy_conn_t *pc) {

	sqlite3 *db;
	sqlite3_stmt *stmt;
	json_object *jobj=NULL;
	char *sqlstr=NULL;
	int id = json_object_get_int(json_object_object_get(pc->game_db_entry,"id"));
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
		id
	);

	if ( (sqlite3_prepare(db,sqlstr,-1,&stmt,NULL) != SQLITE_OK) ){
		locid_debug(DEBUG_DB,NULL,"Ooops.  %s",sqlite3_errmsg(db));
		sqlite3_free(sqlstr);
		sqlite3_close(db);
		return(0);
	}

	int row=0;
	while (sqlite3_step(stmt) != SQLITE_DONE) {
		locid_debug(DEBUG_DB,NULL,"Row %d, has %d columns",
			row,
			sqlite3_column_count(stmt)
		);
		locid_debug(DEBUG_DB,NULL,"%s",sqlite3_column_text(stmt, 0));
		if(sqlite3_column_text(stmt, 0)) {
			jobj = json_tokener_parse((const char*)sqlite3_column_text(stmt, 0));
		}
	}

	if(!jobj) {
		/* there was no mssp data saved. */
		locid_debug(DEBUG_MSSP,NULL,"No previous data =1");
		return(1);
	}

	sqlite3_free(sqlstr);
	sqlite3_finalize(stmt);
	sqlite3_close(db);

	/* jobj has the data now compare the important fields. If any one is
	 * different, return 1 */
	gchar **fields = config->mssp_notable_fields;

	for(int i=0;fields[i];i++) {
		char *a = json_object_get_string(json_object_object_get(jobj,fields[i]));
		char *b = json_object_get_string(json_object_object_get(pc->mssp,fields[i]));

		locid_debug(DEBUG_DB,NULL,
			"Checking MSSP '%s'",
			fields[i]
		);
		if( !a && !b ) continue;

		if( (!a || !b ) ||
			(strcmp(a,b) != 0)
		) {
			ret = 1;
			locid_debug(DEBUG_DB,NULL,
				"MSSP differed in %s, '%s'->'%s'",
				fields[i],a,b
			);
			/*break;*/ 
		}
	}

	/* dont forget to clean up the jobj. */
	json_object_put(jobj);
	locid_debug(DEBUG_MSSP,NULL," =%d",ret);

	return(ret);
	
}

json_object *game_db_mssplookup(char *host, int port, int ssl) {

	sqlite3 *db;
	sqlite3_stmt *stmt;
	json_object *jobj=NULL;
	char *sqlstr;

	if(!config->db_inuse) { 
		return(NULL);
	}

	/* host should already have been validated, but this is important enough to
	 * check again, because it is going into a sql statement as a string. */
	if( !hostname_looks_valid(host) ) {
		return(NULL);
	}

	if ( (sqlite3_open(config->db_location, &db) != SQLITE_OK) ) {
		locid_debug(DEBUG_DB,NULL,"Ooops.  %s",sqlite3_errmsg(db));
		return(NULL);
	}

	sqlstr = sqlite3_mprintf(
		"SELECT DISTINCT JSON_OBJECT( "
			"'name',NAME, "
			"'host',HOST, "
			"'port',PORT, "
			"'ssl',SSL, "
			"'icon',ICON, "
			"'default_game',DEFAULT_GAME, "
			"'game_updated',GAME_UPDATED, "
			"'mssp',MSSP "
		") AS jobj FROM ( "
			"SELECT "
				"g.ID as ID, "
				"MAX(m.CREATED), "
				"COALESCE( g.NAME, json_extract(m.mssp,'$.NAME')) as NAME, "
				"HOST, "
				"PORT, "
				"SSL, "
				"COALESCE( g.ICON, json_extract(m.mssp,'$.ICON')) as ICON, "
				"DEFAULT_GAME, "
				"GAME_UPDATED, "
				"MSSP "
			"FROM GAMEDB AS g "
			"INNER JOIN MSSP AS m ON g.ID == m.GAME "
			"WHERE "
			"HOST IS %Q COLLATE NOCASE AND "
			"PORT IS %d AND "
			"SSL IS %d "
		");",
		host,port,ssl
	);

	if ( (sqlite3_prepare(db,sqlstr,-1,&stmt,NULL) != SQLITE_OK) ){
		locid_debug(DEBUG_DB,NULL,"Ooops.  %s",sqlite3_errmsg(db));
		sqlite3_free(sqlstr);
		sqlite3_close(db);
		return(NULL);
	}

	while (sqlite3_step(stmt) == SQLITE_ROW) {
		jobj = json_tokener_parse((const char*)sqlite3_column_text(stmt, 0));
	}

	sqlite3_free(sqlstr);
	sqlite3_finalize(stmt);
	sqlite3_close(db);

	return(jobj);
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
			"host,port,ssl "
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

	fprintf(stdout,"%s\t%s\t%s %s %s\n",
		"ID",
		"Status     ",
		"Host",
		"Port",
		"SSL"
	);
	fprintf(stdout,"-------------------------------------------------------\n");

	int row=0;
	while (sqlite3_step(stmt) != SQLITE_DONE) {
		int ssl = sqlite3_column_int(stmt,4);
		fprintf(stdout,"%d\t%s\t%s %d %s\n",
			sqlite3_column_int(stmt,0),
			sqlite3_column_text(stmt,1),
			sqlite3_column_text(stmt,2),
			sqlite3_column_int(stmt,3),
			(ssl==1)?"SSL":"tcp"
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
			"host,port,ssl, "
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

	fprintf(stdout,"%s\t%s %s\t%s %s %s\n",
		"ID",
		"Status   ",
		"Days",
		"Host",
		"Port",
		"SSL"
	);
	fprintf(stdout,"-------------------------------------------------------\n");

	int row=0;
	while (sqlite3_step(stmt) != SQLITE_DONE) {
		int ssl = sqlite3_column_int(stmt,3);
		int down = sqlite3_column_int(stmt,4);
		int wasup = sqlite3_column_int(stmt,6);
		fprintf(stdout,"%d\t%s %s %4d\t%s %d %s\n",
			sqlite3_column_int(stmt,0), /* id */
			(wasup==1)?"✔":"✘",
			(down==1)?"Manual":"Auto  ",
			sqlite3_column_int(stmt,5), /* days */
			sqlite3_column_text(stmt,1),/* host */
			sqlite3_column_int(stmt,2), /* port */
			(ssl==1)?"SSL":"tcp"		/* ssl */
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
	char *sqlstr;
	int row, splashlen;
	char *lastsplash,*splash;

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
	if ( (sqlite3_prepare(db,sqlstr,-1,&stmt,NULL) != SQLITE_OK) ){
		locid_log("Ooops.  %s",sqlite3_errmsg(db));
		sqlite3_free(sqlstr);
		sqlite3_close(db);
		return;
	}
	row=0;
	while (sqlite3_step(stmt) != SQLITE_DONE) {
		lastsplash = strdup((const char*)sqlite3_column_text(stmt,0));
		splash = strdup((const char*)sqlite3_column_text(stmt,1));
		splashlen = sqlite3_column_int(stmt,2);
		row++;
		break; /*only doing this once. */
	}
	if(row == 0) {
		lastsplash = strdup("(Never)");
		splash = strdup("");
		splashlen = 0;
	}
	sqlite3_free(sqlstr);
	sqlite3_finalize(stmt);

	sqlstr = sqlite3_mprintf(
		"SELECT "
			"host,port,ssl, "
			"(select status from gamedbstatus where GAMEDBSTATUS.id = gamedb.status), "
			"cast ((julianday(CURRENT_TIMESTAMP) - julianday(coalesce(last_connection,0))) as integer) as fordays, "
			"date(created) "
		"FROM GAMEDB "
		"WHERE id is %d "
		";",
		gameid
	);

	if ( (sqlite3_prepare(db,sqlstr,-1,&stmt,NULL) != SQLITE_OK) ){
		locid_log("Ooops.  %s",sqlite3_errmsg(db));
		goto cleanup;
	}

	GString *splashed = strip_ansi(splash,1);
	fprintf(stdout,"%s\n\n",splashed->str);
	g_string_free(splashed,TRUE);
	fprintf(stdout,"Game ID: %d\n",gameid);

	row=0;
	while (sqlite3_step(stmt) != SQLITE_DONE) {
		fprintf(stdout,"%15.15s: %s %d %s\n",
			"Host",
			sqlite3_column_text(stmt,0),	/* host */
			sqlite3_column_int(stmt,1),	/* port */
			(sqlite3_column_int(stmt,2))?"SSL":"tcp"	/* ssl */
		);
		fprintf(stdout,"%15.15s: %s\n",
			"Created",
			sqlite3_column_text(stmt,5)
		);
		fprintf(stdout,"%15.15s: %s\n",
			"Status",
			sqlite3_column_text(stmt,3)
		);
		int daysago = sqlite3_column_int(stmt,4);
		if(daysago > 365*30) {
			fprintf(stdout,"%15.15s: Never\n",
				"Last Played"
			);
		} else {
			fprintf(stdout,"%15.15s: %d days ago\n",
				"Last Played",
				sqlite3_column_int(stmt,4)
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

	if ( (sqlite3_prepare(db,sqlstr,-1,&stmt,NULL) != SQLITE_OK) ){
		locid_log("Ooops.  %s",sqlite3_errmsg(db));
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
	sqlite3_free(sqlstr);
	sqlite3_finalize(stmt);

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

	if ( (sqlite3_prepare(db,sqlstr,-1,&stmt,NULL) != SQLITE_OK) ){
		locid_log("Ooops.  %s",sqlite3_errmsg(db));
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

	cleanup:

	if(lastsplash) free(lastsplash);
	if(splash) free(splash);
	sqlite3_free(sqlstr);
	sqlite3_finalize(stmt);

	fprintf(stdout,"\n");

	sqlite3_close(db);

	return;
}

void game_db_update(int id,game_db_status_t status) {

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

	if(status == DBSTATUS_NULL) {
		/* it was a deletion request. */
		sqlstr = sqlite3_mprintf(
			"DELETE FROM GAMEDB "
				"WHERE ID IS %d "
			";",
			id
		);
	} else {
		sqlstr = sqlite3_mprintf(
			"UPDATE GAMEDB SET "
				"status = %d "
				"WHERE ID IS %d "
			";",
			status, id
		);
	}

	if ( (ret=sqlite3_exec(db, sqlstr, NULL, NULL, &errmsg)) != SQLITE_OK ) {
		locid_info(NULL,"Ooops.  %s",sqlite3_errmsg(db));
		if(errmsg) sqlite3_free(errmsg);
	} 
	sqlite3_close(db);

	fprintf(stdout,"%s game id %d\n", 
		(status==DBSTATUS_NULL)?"Deleted":"Updated",
		id
	);
	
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

int game_db_update_telopt_name(uint8_t telopt,char *name) {

	char *sqlstr;
	int ret;

	sqlstr = sqlite3_mprintf(
		"INSERT INTO TELOPT_NAMES"
			"(TELOPT, NAME) "
			"VALUES (%d,%Q) "
			"ON CONFLICT(TELOPT) DO UPDATE SET NAME=excluded.name "
		";",
		telopt,
		name
	);
	ret = game_db_exec(NULL,sqlstr);
	sqlite3_free(sqlstr);
	return(ret);
}

void game_db_update_telopt_names(void) {

	for(int i=0;i<=255;i++) {
		game_db_update_telopt_name(i,telopt_name(i));
	}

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
