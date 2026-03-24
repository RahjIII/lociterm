/* endpoint.h - <comment goes here> */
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

#ifndef LOCI_ENDPOINT_H
#define LOCI_ENDPOINT_H

/* global #defines */

/* structs and typedefs */
typedef struct endpoint_req {
	char *scheme;
	char *host;
	char *path;
	int port;
	int use_ssl;
	char *lws_method;
	char *url;
	int priority;
} endpoint_req_t;

#include "proxy.h"

/* exported global variable declarations */

/* exported function declarations */
char *loci_endpoint_to_url(endpoint_req_t *req);
endpoint_req_t * loci_endpoint_from_game_host(proxy_conn_t *pc, char *hostname, int port, int ssl);
endpoint_req_t *loci_endpoint_from_url(proxy_conn_t *pc,char *url);
endpoint_req_t *new_endpoint_req(void);
endpoint_req_t *loci_endpoint_dup(endpoint_req_t *s);
void free_endpoint_req(endpoint_req_t *req);

#endif /* LOCI_ENDPOINT_H */
