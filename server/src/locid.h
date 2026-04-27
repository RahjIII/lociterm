/* locid.h - LociTerm main and config */
/* Created: Wed Apr 27 11:11:03 AM EDT 2022 malakai */
/* $Id: locid.h,v 1.20 2024/11/26 05:33:10 malakai Exp $ */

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

#ifndef LO_LOCID_H
#define LO_LOCID_H

#include <glib.h>

/* global #defines */
#define LOCID_SHORTNAME "locid"
#define LOCID_LONGNAME "Last Outpost Client Implementation Demon"

#ifndef LOCITERM_VERSION
#define LOCITERM_VERSION "2.1.0-dev"
#endif

/* structs and typedefs */
struct locid_conf {
	int listening_port;
	char *log_file;
	char *vhost_name;
	char *mountpoint;
	char *origin;
	char *default_doc;
	gchar **locid_debugflags;
	char *client_security;
	char *client_service;
	char *client_launcher;
	char *game_security;
	char *game_host;
	char *game_service;
	char *game_name;
	char *game_default_endpoint;
	char *game_sws_protocol;
	int  game_sws_validate;
	char *cert_file;
	char *key_file;
	char *chain_file;
	char *locid_proxy_name;
	int game_port;
	int game_usessl;
	int client_localmode;
	int db_inuse;
	char *db_engine;
	char *db_location;
	int db_suggestions;
	GList *db_banned_ports;
	int db_min_protocol;
	int db_allow_numeric_ip;
	int mssp_crawl_delay;
	int mssp_recently_updated;
	gchar **mssp_notable_fields;
	int scan_enabled;
	int scan_dry_run;
	int scan_forced;
	int scan_fix_id;	/* used to pass a single id into the forced scanner */
	int scan_check_interval;
	int scan_expired;
	int scan_down;
	int scan_batch_size;
	int scan_batch_delay;
	char *scan_contact_url;
};

/* exported global variable declarations */
extern struct locid_conf *config;

/* exported function declarations */
char *get_proxy_name(void);
struct lws_context *locid_get_default_lws_context(void);
void locid_stop(void);
int parseidarg(char *arg, int *gameid, int *epid);

#endif /* LO_LOCID_H */
