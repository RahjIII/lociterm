/* debug.c - Debugging and loggin code for LociTerm */
/* Created: Wed Mar  3 11:09:27 PM EST 2021 malakai */
/* $Id: debug.c,v 1.7 2024/09/15 16:39:29 malakai Exp $*/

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

#include <stdio.h>
#include <stdarg.h>
#include <time.h>
#include <string.h>
#include <sys/types.h>
#include <unistd.h>
#include <stdlib.h>
#include <errno.h>
#include <glib.h>
#include <zlib.h>

#ifdef HAVE_LOCOLOR
#include <locolor.h>
#endif

#include "debug.h"

/* local variables */
unsigned int global_debug_facility = DEBUG_OFF;

FILE *locid_logfile;

/* local functions */
int loci_log_autocolor(char *buf, size_t size, char *src);

const gchar *debug_names[DEBUG_MAX] = {
	"break",
	"log",
	"client",
	"game",
	"mssp",
	"lws",
	"telnet",
	"db",
	"eventno",
	"proxy",
	"scan",
	"gmcp"
};

void set_debug_from_strvec(gchar **vec) {

	global_debug_facility = DEBUG_OFF;

	for(int i=0;i<DEBUG_MAX;i++) {
		if(g_strv_contains((const gchar* const *)vec,debug_names[i])) {
			global_debug_facility |= (1<<i);
		}
	}
}

void locid_log_reinit(char *pathname) {
	locid_log_quit();
	locid_log_init(pathname);
}

void locid_log_init(char *pathname) {
	FILE *out;

	#ifdef HAVE_LOCOLOR
	locolor_init();
	rgba_context *ctx = resolve_ctx(NULL);
	ctx->color_mode = color_mode_from_env();
	ctx->contrast_ratio = 4.0;
	#endif

	locid_logfile = stderr;
	if(pathname && *pathname) {

		if(! (out=fopen(pathname,"a"))) {
			locid_log("Can't write log-file '%s': %s",pathname,strerror(errno));
			// exit(EXIT_FAILURE);
		} else {
			locid_logfile = out;
		}
	}
}

void locid_log_quit(void) {
	if(locid_logfile != stderr) {
		fclose(locid_logfile);
	}
	#ifdef HAVE_LOCOLOR
	locolor_quit();
	#endif
}
	
void locid_log(char *str, ...)
{
	va_list ap;
	long ct;
	char *tmstr;
	char vbuf[LOG_BUF_LEN];
	int slen;
	*vbuf = '\0';

	va_start(ap, str);
	vsnprintf(vbuf, sizeof(vbuf) - 1, str, ap);
	va_end(ap);

	ct = time(0);
	tmstr = asctime(localtime(&ct));
	*(tmstr + strlen(tmstr) - 1) = '\0';

	if((slen = strlen(vbuf))>0) {
		if((*(vbuf+slen-1)) == '\n') {
			fprintf(locid_logfile, "%s %s", tmstr, vbuf);
		} else {
			fprintf(locid_logfile, "%s %s\n", tmstr, vbuf);
		}
	}

	fflush(locid_logfile);
}

int locid_ssl_err_cb(const char *str, size_t len, void *u) {
	locid_log("%s: %.*s",(char *)u,len-1,str);
	return(0);
}

/* defining this to return 0 tells lws not to include a time stamp. */
int lwsl_timestamp(int level, char *p, size_t len) {
	return(0);
}

/* ...cause we'll be using this logger instead. */
void locid_log_lws(int level, char *str) {
	locid_Debug("LWS",DEBUG_LWS,NULL,"Level %d, %s",level,str);
}

void locid_Debug(const char *caller, int facility, proxy_conn_t *pc, char *str, ...) {

	va_list ap;
	char vbuf[LOG_BUF_LEN];
	char *v,*eov;

	if(((facility) & global_debug_facility) == 0) { 
		return;
	}

	v = vbuf;
	eov = vbuf + sizeof(vbuf)-1;

	if(pc) {
		char pcbuf[80];
		g_snprintf(pcbuf,sizeof(pcbuf),"[%d] ",pc->id);
		v += loci_log_autocolor(v,eov-v,pcbuf);
		v += g_snprintf(v,eov-v,"%s",pcbuf);
		v += loci_log_autocolor(v,eov-v,NULL);
	}
	if(caller) {
		v += loci_log_autocolor(v,eov-v,caller);
		v += g_snprintf(v,eov-v,"%s(): ",caller);
		v += loci_log_autocolor(v,eov-v,NULL);
	}

	va_start(ap,str);
	g_vsnprintf(v,eov-v,str,ap);
	va_end(ap);

	locid_log("%s",vbuf);

	if(global_debug_facility & DEBUG_BREAK) {
		locid_breakpoint(facility);
	}
}

int locid_breakpoint(int code) {
	static int count = 0;
	count++;
	return(count);
}

/* a manually crafted decoder for lws_callback_reasons */
const char *locid_lws_decode(int reason) {

	const char *reasonstr[256] = {
		[0] =  "LWS_CALLBACK_ESTABLISHED",
		[1] =  "LWS_CALLBACK_CLIENT_CONNECTION_ERROR",
		[2] =  "LWS_CALLBACK_CLIENT_FILTER_PRE_ESTABLISH",
		[3] =  "LWS_CALLBACK_CLIENT_ESTABLISHED",
		[4] =  "LWS_CALLBACK_CLOSED",
		[5] =  "LWS_CALLBACK_CLOSED_HTTP",
		[6] =  "LWS_CALLBACK_RECEIVE",
		[7] =  "LWS_CALLBACK_RECEIVE_PONG",
		[8] =  "LWS_CALLBACK_CLIENT_RECEIVE",
		[9] =  "LWS_CALLBACK_CLIENT_RECEIVE_PONG",
		[10] =  "LWS_CALLBACK_CLIENT_WRITEABLE",
		[11] =  "LWS_CALLBACK_SERVER_WRITEABLE",
		[12] =  "LWS_CALLBACK_HTTP",
		[13] =  "LWS_CALLBACK_HTTP_BODY",
		[14] =  "LWS_CALLBACK_HTTP_BODY_COMPLETION",
		[15] =  "LWS_CALLBACK_HTTP_FILE_COMPLETION",
		[16] =  "LWS_CALLBACK_HTTP_WRITEABLE",
		[17] =  "LWS_CALLBACK_FILTER_NETWORK_CONNECTION",
		[18] =  "LWS_CALLBACK_FILTER_HTTP_CONNECTION",
		[19] =  "LWS_CALLBACK_SERVER_NEW_CLIENT_INSTANTIATED",
		[20] =  "LWS_CALLBACK_FILTER_PROTOCOL_CONNECTION",
		[21] =  "LWS_CALLBACK_OPENSSL_LOAD_EXTRA_CLIENT_VERIFY_CERTS",
		[22] =  "LWS_CALLBACK_OPENSSL_LOAD_EXTRA_SERVER_VERIFY_CERTS",
		[23] =  "LWS_CALLBACK_OPENSSL_PERFORM_CLIENT_CERT_VERIFICATION",
		[24] =  "LWS_CALLBACK_CLIENT_APPEND_HANDSHAKE_HEADER",
		[25] =  "LWS_CALLBACK_CONFIRM_EXTENSION_OKAY",
		[26] =  "LWS_CALLBACK_CLIENT_CONFIRM_EXTENSION_SUPPORTED",
		[27] =  "LWS_CALLBACK_PROTOCOL_INIT",
		[28] =  "LWS_CALLBACK_PROTOCOL_DESTROY",
		[29] =  "LWS_CALLBACK_WSI_CREATE",
		[30] =  "LWS_CALLBACK_WSI_DESTROY",
		[31] =  "LWS_CALLBACK_GET_THREAD_ID",
		[32] =  "LWS_CALLBACK_ADD_POLL_FD",
		[33] =  "LWS_CALLBACK_DEL_POLL_FD",
		[34] =  "LWS_CALLBACK_CHANGE_MODE_POLL_FD",
		[35] =  "LWS_CALLBACK_LOCK_POLL",
		[36] =  "LWS_CALLBACK_UNLOCK_POLL",
		[38] =  "LWS_CALLBACK_WS_PEER_INITIATED_CLOSE",
		[39] =  "LWS_CALLBACK_WS_EXT_DEFAULTS",
		[40] =  "LWS_CALLBACK_CGI",
		[41] =  "LWS_CALLBACK_CGI_TERMINATED",
		[42] =  "LWS_CALLBACK_CGI_STDIN_DATA",
		[43] =  "LWS_CALLBACK_CGI_STDIN_COMPLETED",
		[44] =  "LWS_CALLBACK_ESTABLISHED_CLIENT_HTTP",
		[45] =  "LWS_CALLBACK_CLOSED_CLIENT_HTTP",
		[46] =  "LWS_CALLBACK_RECEIVE_CLIENT_HTTP",
		[47] =  "LWS_CALLBACK_COMPLETED_CLIENT_HTTP",
		[48] =  "LWS_CALLBACK_RECEIVE_CLIENT_HTTP_READ",
		[49] =  "LWS_CALLBACK_HTTP_BIND_PROTOCOL",
		[50] =  "LWS_CALLBACK_HTTP_DROP_PROTOCOL",
		[51] =  "LWS_CALLBACK_CHECK_ACCESS_RIGHTS",
		[52] =  "LWS_CALLBACK_PROCESS_HTML",
		[53] =  "LWS_CALLBACK_ADD_HEADERS",
		[54] =  "LWS_CALLBACK_SESSION_INFO",
		[55] =  "LWS_CALLBACK_GS_EVENT",
		[56] =  "LWS_CALLBACK_HTTP_PMO",
		[57] =  "LWS_CALLBACK_CLIENT_HTTP_WRITEABLE",
		[58] =  "LWS_CALLBACK_OPENSSL_PERFORM_SERVER_CERT_VERIFICATION",
		[59] =  "LWS_CALLBACK_RAW_RX",
		[60] =  "LWS_CALLBACK_RAW_CLOSE",
		[61] =  "LWS_CALLBACK_RAW_WRITEABLE",
		[62] =  "LWS_CALLBACK_RAW_ADOPT",
		[63] =  "LWS_CALLBACK_RAW_ADOPT_FILE",
		[64] =  "LWS_CALLBACK_RAW_RX_FILE",
		[65] =  "LWS_CALLBACK_RAW_WRITEABLE_FILE",
		[66] =  "LWS_CALLBACK_RAW_CLOSE_FILE",
		[67] =  "LWS_CALLBACK_SSL_INFO",
		[69] =  "LWS_CALLBACK_CHILD_CLOSING",
		[70] =  "LWS_CALLBACK_CGI_PROCESS_ATTACH",
		[71] =  "LWS_CALLBACK_EVENT_WAIT_CANCELLED",
		[72] =  "LWS_CALLBACK_VHOST_CERT_AGING",
		[73] =  "LWS_CALLBACK_TIMER",
		[74] =  "LWS_CALLBACK_VHOST_CERT_UPDATE",
		[75] =  "LWS_CALLBACK_CLIENT_CLOSED",
		[76] =  "LWS_CALLBACK_CLIENT_HTTP_DROP_PROTOCOL",
		[77] =  "LWS_CALLBACK_WS_SERVER_BIND_PROTOCOL",
		[78] =  "LWS_CALLBACK_WS_SERVER_DROP_PROTOCOL",
		[79] =  "LWS_CALLBACK_WS_CLIENT_BIND_PROTOCOL",
		[80] =  "LWS_CALLBACK_WS_CLIENT_DROP_PROTOCOL",
		[81] =  "LWS_CALLBACK_RAW_SKT_BIND_PROTOCOL",
		[82] =  "LWS_CALLBACK_RAW_SKT_DROP_PROTOCOL",
		[83] =  "LWS_CALLBACK_RAW_FILE_BIND_PROTOCOL",
		[84] =  "LWS_CALLBACK_RAW_FILE_DROP_PROTOCOL",
		[85] =  "LWS_CALLBACK_CLIENT_HTTP_BIND_PROTOCOL",
		[86] =  "LWS_CALLBACK_HTTP_CONFIRM_UPGRADE",
		[89] =  "LWS_CALLBACK_RAW_PROXY_CLI_RX",
		[90] =  "LWS_CALLBACK_RAW_PROXY_SRV_RX",
		[91] =  "LWS_CALLBACK_RAW_PROXY_CLI_CLOSE",
		[92] =  "LWS_CALLBACK_RAW_PROXY_SRV_CLOSE",
		[93] =  "LWS_CALLBACK_RAW_PROXY_CLI_WRITEABLE",
		[94] =  "LWS_CALLBACK_RAW_PROXY_SRV_WRITEABLE",
		[95] =  "LWS_CALLBACK_RAW_PROXY_CLI_ADOPT",
		[96] =  "LWS_CALLBACK_RAW_PROXY_SRV_ADOPT",
		[97] =  "LWS_CALLBACK_RAW_PROXY_CLI_BIND_PROTOCOL",
		[98] =  "LWS_CALLBACK_RAW_PROXY_SRV_BIND_PROTOCOL",
		[99] =  "LWS_CALLBACK_RAW_PROXY_CLI_DROP_PROTOCOL",
		[100] =  "LWS_CALLBACK_RAW_PROXY_SRV_DROP_PROTOCOL",
		[101] =  "LWS_CALLBACK_RAW_CONNECTED",
		[102] =  "LWS_CALLBACK_VERIFY_BASIC_AUTHORIZATION",
		[103] =  "LWS_CALLBACK_WSI_TX_CREDIT_GET",
		[104] =  "LWS_CALLBACK_CLIENT_HTTP_REDIRECT",
		[105] =  "LWS_CALLBACK_CONNECTING",
		[200] =  "LWS_CALLBACK_MQTT_NEW_CLIENT_INSTANTIATED",
		[201] =  "LWS_CALLBACK_MQTT_IDLE",
		[202] =  "LWS_CALLBACK_MQTT_CLIENT_ESTABLISHED",
		[203] =  "LWS_CALLBACK_MQTT_SUBSCRIBED",
		[204] =  "LWS_CALLBACK_MQTT_CLIENT_WRITEABLE",
		[205] =  "LWS_CALLBACK_MQTT_CLIENT_RX",
		[206] =  "LWS_CALLBACK_MQTT_UNSUBSCRIBED",
		[207] =  "LWS_CALLBACK_MQTT_DROP_PROTOCOL",
		[208] =  "LWS_CALLBACK_MQTT_CLIENT_CLOSED",
		[209] =  "LWS_CALLBACK_MQTT_ACK",
		[210] =  "LWS_CALLBACK_MQTT_RESEND",
		[211] =  "LWS_CALLBACK_MQTT_UNSUBSCRIBE_TIMEOUT",
		[212] =  "LWS_CALLBACK_MQTT_SHADOW_TIMEOUT",
		[213] =  "LWS_CALLBACK_HTTP_INTERCEPTOR_CHECK",
	};

	if(reason < 0) { 
		return("UNKNOWN_LWS_CALLBACK");
	}

	if(reason >= 1000) { 
		return("LWS_CALLBACK_USER");
	}

	if(reasonstr[reason] == NULL) {
		return("UNKNOWN_LWS_CALLBACK");
	}

	return(reasonstr[reason]);

}

/* uses a crc32 algorithm to pick a consistent color based on the string in
 * src. If src is null, normal color is set. */
int loci_log_autocolor(char *buf, size_t size, char *src) {

	#ifndef HAVE_LOCOLOR
	return(0);
	#else

	if(!isatty(fileno(locid_logfile))) return(0);

	uLong crc=0;

	if(!src) {
		/* turn off the color. */
		return(sgr_ansiNormal(buf,size,resolve_ctx(NULL)));
	}

	crc = crc32_z(crc,Z_NULL,0);
	crc = crc32_z(crc,(const unsigned char *)src,strlen(src));

	int r,g,b;
	r= (crc&0xff0000)>>16;
	g= (crc&0x00ff00)>>8;
	b= (crc&0x0000ff);
	rgba_t color = rgba_from_channel(r,g,b,0xFF);

	return(sgr_ansiColor(buf,size,color,resolve_ctx(NULL)));
	#endif
}


