/* gmcp.h - locid gmcp handling code */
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


#ifndef LOCI_GMCP_H
#define LOCI_GMCP_H

/* global #defines */

/* structs and typedefs */
enum gmcp_source_t {
	GMCP_CLIENT = 0,
	GMCP_SERVER = 1,
	GMCP_MAX = 2
};
typedef enum gmcp_source_t gmcp_source_t;

/* exported global variable declarations */

/* exported function declarations */
int loci_gmcp_filter(proxy_conn_t *pc, gmcp_source_t from, const char *buffer, size_t size);
json_object *loci_gmcp_parse( proxy_conn_t *pc, const char *buffer, size_t size);


#endif /* LOCI_GMCP_H */
