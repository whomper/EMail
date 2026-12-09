/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * mime.h - reading internet messages: headers, MIME structure, the
 * readable text (plain text preferred, HTML turned into text) and the
 * attachments. All text comes out in the Atari character set.
 */
#ifndef MIME_H
#define MIME_H

#include "links.h"

#define MIME_MAXPARTS 32

enum { ENC_7BIT, ENC_BASE64, ENC_QP };

typedef struct {
	char *name;		/* file name (Atari charset), never NULL */
	char *type;		/* "image/jpeg" */
	long off, len;		/* encoded body inside the raw message */
	short enc;		/* ENC_* */
	long size;		/* approximate decoded size */
	char *summary;		/* a calendar invitation's SUMMARY (Atari charset), or NULL */
	char *left;		/* left on the server (a large message: decided 21 Nov 2026):
				   its IMAP section ("2"), or NULL */
} MIMEPART;

typedef struct {
	char *from, *to, *cc, *reply_to, *subject, *date;	/* decoded */
	char *message_id, *references, *in_reply_to, *list_post;	/* raw */
	char *text;		/* body to show, lines separated by \n */
	long textlen;
	short html;		/* the text came from HTML */
	short nlinks;		/* the HTML's <a href>s, on text[at..at+n) */
	MLINK *links;
	short nparts;
	MIMEPART parts[MIME_MAXPARTS];
} MSG;

MSG  *mime_parse(const char *raw, long len);
void  mime_free(MSG *m);
/* the text mime_parse shows, in UTF-8 (for the Gateway's translation; malloc'd) */
char *mime_text_utf8(const char *raw, long len, long *outlen);
/* An attachment's transfer encoding decoded a piece at a time, as it
   comes (an attachment left on the server, written to a file as it is
   downloaded): mime_dec_feed decodes in[0..n) into out (room for n + 4
   bytes) and returns how many; what ends a piece half way (a base64
   quantum, a quoted-printable "=4") is kept for the next */
#define MIME_DEC_PIECE 4096
typedef struct {
	short enc;		/* ENC_* */
	short bits, done;	/* base64: bits held; '=' seen */
	unsigned long acc;
	short nc;		/* quoted-printable: bytes kept from the last piece */
	char work[MIME_DEC_PIECE + 4];
} MIMEDEC;
void mime_dec_init(MIMEDEC *d, const char *encoding);	/* "base64", "quoted-printable", else as it is */
long mime_dec_feed(MIMEDEC *d, const char *in, long n, char *out);
/* the part's encoding as a name, for mime_dec_init */
const char *mime_enc_name(short enc);
/* decoded bytes of an attachment, malloc'ed */
char *mime_part_data(const char *raw, const MIMEPART *p, long *outlen);
/* 1: a calendar invitation (text/calendar, application/ics, or *.ics), for ECal */
int mime_is_calendar(const MIMEPART *p);
/* 1: a PDF document (application/pdf, or *.pdf), for EPDF */
int mime_is_pdf(const MIMEPART *p);

/* the unfolded value of header `name` in the header block hdr[0..n), malloc'ed, or NULL */
char *mime_header(const char *hdr, long n, const char *name);
/* fields names[0..k-1] into out[] in one pass (the first of each, or NULL;
   free each); k at most MIME_HEADERS_MAX */
#define MIME_HEADERS_MAX 8
void mime_headers(const char *hdr, long n, const char *const *names, char **out, int k);
/* a parameter (charset, boundary, name...) of a structured header value */
char *mime_param(const char *value, const char *param);
/* length of the header block (up to and including the blank line) */
long  mime_header_len(const char *raw, long len);

/* Atari text of an HTML document */
char *html_to_text(const char *html, long n, long *outlen);
/* the same, with its <a href>s (the ones links.h opens, at most
   MIME_MAXLINKS) on the text: *links malloc'ed, each url too */
char *html_to_text_links(const char *html, long n, long *outlen, MLINK **links, short *nlinks);

/* "Name <a@b>" -> a@b and Name parts (Atari text), into caller buffers */
void  addr_split(const char *addr, char *name, int nsize, char *email, int esize);

/* RFC 2822 date -> seconds since 1970 UTC (0 if unreadable) */
unsigned long mime_date(const char *s);

#endif
