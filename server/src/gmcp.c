/* gmcp.c - locid gmcp handling code */
/* Created: Tue Dec 15 11:06:26 AM EST 2026 malakai */

/* Copyright © 2026 Jeff Jahr <malakai@jeffrika.com>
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

#include <stdio.h>
#include <ctype.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <glib.h>
#include <json-c/json.h>

#include "debug.h"
#include "proxy.h"
#include "gamedb.h"

#include "gmcp.h"

/* local #defines */

/* structs and typedefs */

/* local variable declarations */

/* function declarations */

/* loci_gmcp_filter - returns 1 if command was handled by the filter and should
 * NOT be processed further, 0 otherwise. */
int loci_gmcp_filter(proxy_conn_t *pc, gmcp_source_t from, const char *buffer, size_t size) {

	if(from==GMCP_CLIENT) return(0);
	 
	gchar *split = g_utf8_strchr(buffer,size,g_utf8_get_char(" "));

	if(split == NULL) {
		split = buffer+size;
	}
	gchar *module = g_strndup(buffer,split-buffer);
	gchar *data = g_strndup(split+1,size-(split-buffer));

	
	locid_debug(DEBUG_GMCP,pc,"%s module '%s' %d data bytes",
		(from==GMCP_CLIENT)?"Client":"Server",
		module,
		strlen(data)
	);

	if(!strcasecmp("Core.Supports.Set",module)) {
		loci_proxy_set_gmcp_supports_list(pc,buffer,size);
	}

	g_free(data);
	g_free(module);
	return(0);
}

/* returns a two item jason object { module: string, data: object } parsed from
 * the GMCP message. Caller owns the returned object. */
json_object *loci_gmcp_parse( proxy_conn_t *pc, const char *buffer, size_t size) {

	json_object *jobj = json_object_new_object();

	gchar *split = g_utf8_strchr(buffer,size,g_utf8_get_char(" "));

	if(split == NULL) {
		split = buffer+size;
	}
	gchar *module = g_strndup(buffer,split-buffer);
	
	json_object_object_add(jobj,"module",
		json_object_new_string(module)
	);
	g_free(module);

	gchar *data = g_strndup(split+1,size-(split-buffer));
	json_object_object_add(jobj,"data",
		json_tokener_parse(data)
	);
	g_free(data);
	return(jobj);
}

