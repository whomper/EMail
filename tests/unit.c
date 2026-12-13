/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/*
 * unit.c - checks of the mail core that need no server: charsets
 * (Hebrew included), MIME decoding, message building, bidi, dates.
 * Built for the development machine by `make test`.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include "charset.h"
#include "mime.h"
#include "compose.h"
#include "store.h"
#include "bidi.h"
#include "util.h"
#include "plat.h"
#include "tls.h"
#include "secret.h"

static int fails, checks;

#define CHECK(cond, ...) do { checks++; if (!(cond)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

/* Atari bytes for the Hebrew word shalom (shin lamed vav final-mem) */
static const char shalom_atari[] = "\xD6\xCD\xC7\xDA";
static const char shalom_utf8[] = "\xD7\xA9\xD7\x9C\xD7\x95\xD7\x9D";

static void t_charset(void)
{
	char *s;
	long n;

	s = cs_to_atari(shalom_utf8, strlen(shalom_utf8), CS_UTF8, &n);
	CHECK(n == 4 && !memcmp(s, shalom_atari, 4), "utf8 hebrew -> atari got %ld bytes", n);
	free(s);

	/* ISO-8859-8 and windows-1255 shalom: F9 EC E5 ED */
	s = cs_to_atari("\xF9\xEC\xE5\xED", 4, CS_ISO8859_8, &n);
	CHECK(n == 4 && !memcmp(s, shalom_atari, 4), "iso-8859-8 hebrew");
	free(s);
	s = cs_to_atari("\xF9\xEC\xE5\xED", 4, CS_CP1255, &n);
	CHECK(n == 4 && !memcmp(s, shalom_atari, 4), "cp1255 hebrew");
	free(s);

	/* niqqud and direction marks disappear */
	s = cs_to_atari("\xD7\xA9\xD6\xB8\xE2\x80\x8F", 7, CS_UTF8, &n);
	CHECK(n == 1 && (unsigned char)s[0] == 0xD6, "niqqud dropped, got %ld", n);
	free(s);

	/* Latin-1 accents map to the ST font; curly quotes become ASCII */
	/* a UTF-8 letter split between two encoded words */
	{
		char *d = hdr_decode("=?UTF-8?B?1w==?= =?UTF-8?B?qQ==?=");
		CHECK(d && !strcmp(d, "\xD6"), "utf-8 letter split across words");
		free(d);
	}
	/* real Latin-1 capitals stay Latin-1 */
	s = cs_to_atari("\xC7" "a a \xE9t\xE9 \xC9\xC9", 11, CS_LATIN1, &n);
	CHECK(n == 11 && (unsigned char)s[0] == 0x80 && (unsigned char)s[10] == 0x90, "latin-1 kept");
	free(s);
	s = cs_to_atari("caf\xC3\xA9 \xE2\x80\x9Cok\xE2\x80\x9D", 14, CS_UTF8, &n);
	CHECK(!strcmp(s, "caf\x82 \"ok\""), "accents/quotes: %s", s);
	free(s);

	s = atari_to_utf8(shalom_atari, 4, &n);
	CHECK(n == 8 && !memcmp(s, shalom_utf8, 8), "atari -> utf8 hebrew");
	free(s);

	s = hdr_decode("=?UTF-8?B?16nXnNeV150=?= =?UTF-8?Q?_world?=");
	CHECK(!strcmp(s, "\xD6\xCD\xC7\xDA world"), "rfc2047 decode: [%s]", s);
	free(s);

	s = hdr_decode("=?windows-1255?Q?=F9=EC=E5=ED?= from Tel Aviv");
	CHECK(!strcmp(s, "\xD6\xCD\xC7\xDA from Tel Aviv"), "rfc2047 cp1255: [%s]", s);
	free(s);

	s = hdr_encode("Shalom \xD6\xCD\xC7\xDA");
	CHECK(!strncmp(s, "=?UTF-8?B?", 10), "rfc2047 encode: %s", s);
	{
		char *back = hdr_decode(s);
		CHECK(!strcmp(back, "Shalom \xD6\xCD\xC7\xDA"), "encode round trip [%s]", back);
		free(back);
	}
	free(s);

	s = mutf7_to_atari("&BdIF3AXTBdk-");	/* gimel lamed dalet yod */
	CHECK(!strcmp(s, "\xC4\xCD\xC5\xCB"), "mutf7 decode [%s]", s);
	{
		char *e = atari_to_mutf7(s);
		CHECK(!strcmp(e, "&BdIF3AXTBdk-"), "mutf7 encode [%s]", e);
		free(e);
	}
	free(s);
	s = mutf7_to_atari("Tom &- Jerry");
	CHECK(!strcmp(s, "Tom & Jerry"), "mutf7 ampersand");
	free(s);

	s = qp_decode("a=3Db=\r\nc", 10, 0, &n);
	CHECK(!strcmp(s, "a=bc"), "qp decode [%s]", s);
	free(s);
	s = base64_decode("aGVsbG8=", 8, &n);
	CHECK(n == 5 && !strcmp(s, "hello"), "base64");
	free(s);
}

static const char *multipart =
	"From: =?UTF-8?B?15PXoNeU?= <dana@example.com>\r\n"
	"To: me@example.com\r\n"
	"Subject: =?UTF-8?B?16nXnNeV150=?=\r\n"
	"Date: Thu, 08 Oct 2026 18:30:00 +0300\r\n"
	"Message-ID: <abc@example.com>\r\n"
	"MIME-Version: 1.0\r\n"
	"Content-Type: multipart/mixed; boundary=\"XX\"\r\n"
	"\r\n"
	"preamble\r\n"
	"--XX\r\n"
	"Content-Type: multipart/alternative; boundary=YY\r\n"
	"\r\n"
	"--YY\r\n"
	"Content-Type: text/plain; charset=utf-8\r\n"
	"Content-Transfer-Encoding: base64\r\n"
	"\r\n"
	"16nXnNeV150gMTk5MA==\r\n"
	"--YY\r\n"
	"Content-Type: text/html; charset=utf-8\r\n"
	"Content-Transfer-Encoding: base64\r\n"
	"\r\n"
	"PHA+16nXnNeV150gMTk5MDwvcD4=\r\n"
	"--YY--\r\n"
	"--XX\r\n"
	"Content-Type: image/png; name=\"pic.png\"\r\n"
	"Content-Disposition: attachment; filename*=utf-8''%D7%AA.png\r\n"
	"Content-Transfer-Encoding: base64\r\n"
	"\r\n"
	"iVBORw0KGgo=\r\n"
	"--XX--\r\n";

static void t_mime(void)
{
	MSG *m = mime_parse(multipart, strlen(multipart));
	long n;
	char *d;
	CHECK(m != 0, "parse");
	CHECK(!strcmp(m->subject, shalom_atari), "subject [%s]", m->subject);
	CHECK(!strcmp(m->text, "\xD6\xCD\xC7\xDA 1990") && m->html, "the HTML part chosen: [%s]", m->text);
	CHECK(m->nparts == 1, "one attachment, got %d", m->nparts);
	CHECK(m->nparts && !strcmp(m->parts[0].name, "\xD7.png"), "rfc2231 filename [%s]",
	      m->nparts ? m->parts[0].name : "");
	d = mime_part_data(multipart, &m->parts[0], &n);
	CHECK(n == 8 && !memcmp(d, "\x89PNG\r\n\x1a\n", 8), "attachment data %ld", n);
	free(d);
	CHECK(m->nparts && !mime_is_pdf(&m->parts[0]), "a PNG is no PDF");
	{
		MIMEPART p;
		memset(&p, 0, sizeof(p));
		p.type = "application/pdf";
		p.name = "";
		CHECK(mime_is_pdf(&p), "application/pdf is a PDF");
		p.type = "application/octet-stream";
		p.name = "Invoice.PDF";
		CHECK(mime_is_pdf(&p), "an octet-stream named .PDF is a PDF");
		p.name = "pdf";
		CHECK(!mime_is_pdf(&p), "a name that is only \"pdf\" is not");
	}
	{
		/* a parameter's forms (RFC 2231): every one gives the whole name */
		static const struct { const char *v, *want; } pc[] = {
			{ "attachment; filename=\"a b.pdf\"", "a b.pdf" },
			{ "attachment; filename=plain.png", "plain.png" },
			{ "attachment;\r\n filename*=utf-8''%D7%AA.png", "\xD7.png" },
			{ "attachment; filename*0=\"Holiday photo \"; filename*1=\"on the beach.jpg\"",
			  "Holiday photo on the beach.jpg" },
			{ "attachment; filename*0*=utf-8''%D7%AA%20; filename*1=\"two.png\"", "\xD7 two.png" },
			{ "attachment; filename*1=\"b.txt\"; filename*0=\"a\"", "ab.txt" },
			{ "attachment; filename=\"old.doc\"; filename*=utf-8''new.doc", "new.doc" },
			{ "attachment; size=10", 0 },
		};
		int k;
		for (k = 0; k < (int)(sizeof(pc) / sizeof(pc[0])); k++) {
			char *v = mime_param(pc[k].v, "filename");
			CHECK(pc[k].want ? v && !strcmp(v, pc[k].want) : !v, "mime_param [%s]: [%s]", pc[k].v, v ? v : "(none)");
			free(v);
		}
	}
	{
		/* mime_headers: several fields in one pass, as mime_header one by one */
		static const char *const names[5] = { "From", "Subject", "To", "Date", "Content-Type" };
		const char *h = "Received: from x\r\n\tby y\r\nfrom: A <a@x>\r\nX-From: no\r\nSubjectx: no\r\n"
				"Subject: one\r\n two\r\nTo:b@x\r\nSubject: second\r\n"
				"Content-Type: multipart/mixed;\r\n\tboundary=\"q\"\r\n\r\nTo: body\r\n";
		long hl = mime_header_len(h, (long)strlen(h));
		char *v[5];
		int k;
		mime_headers(h, hl, names, v, 5);
		CHECK(v[0] && !strcmp(v[0], "A <a@x>"), "mime_headers From: [%s]", v[0] ? v[0] : "(none)");
		CHECK(v[1] && !strcmp(v[1], "one two"), "mime_headers Subject, folded, the first: [%s]", v[1] ? v[1] : "(none)");
		CHECK(v[2] && !strcmp(v[2], "b@x"), "mime_headers To: [%s]", v[2] ? v[2] : "(none)");
		CHECK(!v[3], "mime_headers: no Date");
		CHECK(v[4] && !strcmp(v[4], "multipart/mixed;\tboundary=\"q\""), "mime_headers Content-Type: [%s]",
		      v[4] ? v[4] : "(none)");
		for (k = 0; k < 5; k++) {
			char *one = mime_header(h, hl, names[k]);
			CHECK(one ? v[k] && !strcmp(one, v[k]) : !v[k], "mime_headers and mime_header agree on %s", names[k]);
			free(one);
			free(v[k]);
		}
		CHECK(!mime_header(h, hl, "X"), "mime_header: no X");
	}
	CHECK(mime_date("Thu, 08 Oct 2026 18:30:00 +0300") == 1791473400UL,
	      "date %lu", mime_date("Thu, 08 Oct 2026 18:30:00 +0300"));
	mime_free(m);

	{
		const char *h = "<html><head><style>p{}</style></head><body><p>Hello&nbsp;<b>you</b></p>"
				"<ul><li>one</li><li>&#1513;</li></ul>&lt;3</body></html>";
		char *t = html_to_text(h, strlen(h), &n);
		CHECK(!strcmp(t, "Hello you\n\n  - one\n  - \xD6\n<3"), "html: [%s]", t);
		free(t);
	}
	{
		/* a shop's dispatch note: its inbox preview line in a hidden div,
		   padded with invisible characters (a user's fault, 12 Dec 2026:
		   rows of '?' above the message); none of it shown, nor a hidden
		   span, an Outlook-hidden table, nor elements nested inside them */
		long n;
		const char *h = "<body><img src=\"x.gif\" alt=\"\" /><div style=\"display:none;font-size:1px;"
				"max-height:0px;opacity:0;overflow:hidden;\">Sent: 1 parcel&#847; &zwnj; &nbsp; &#8199; &shy;"
				"&#847; &zwnj; &nbsp; &#8199; &shy;<div>inner</div>&#847; &zwnj;</div>"
				"<span style=\"visibility: hidden\">ghost</span><table style='mso-hide:all'><tr><td>"
				"outlook</td></tr></table><p>Your parcel was sent!</p><div style=\"display:block\">Track it</div>"
				"<div style=\"display: none\"/>after</body>";
		char *t = html_to_text(h, strlen(h), &n);
		CHECK(!strcmp(t, "Your parcel was sent!\n\nTrack it\nafter"), "html hidden: [%s]", t);
		free(t);
	}
	{
		/* found by its colons: blanks before one, capitals, a link's colon
		   first; nodisplay and a value that only starts with none are no match */
		long n;
		const char *h = "<p><a href=\"https://x.example/\" style=\"DISPLAY :  None\">gone</a>"
				"<b style=\"nodisplay:none\">one</b> <i style=\"display:nonesuch\">two</i></p>";
		char *t = html_to_text(h, strlen(h), &n);
		CHECK(!strcmp(t, "one two"), "html hidden by colon: [%s]", t);
		free(t);
	}
	{
		char name[64], email[64];
		addr_split("\"Cohen, Dana\" <dana@example.com>", name, 64, email, 64);
		CHECK(!strcmp(name, "Cohen, Dana") && !strcmp(email, "dana@example.com"), "addr_split %s|%s", name, email);
		addr_split("avi@example.org (Avi)", name, 64, email, 64);
		CHECK(!strcmp(name, "Avi") && !strcmp(email, "avi@example.org"), "addr_split comment %s|%s", name, email);
	}
}

/* the address link_next finds first in s, or "" */
static const char *first_link(const char *s)
{
	static char out[200];
	long at, n;
	out[0] = 0;
	if (link_next(s, (long)strlen(s), 0, &at, &n) && n < (long)sizeof(out)) {
		memcpy(out, s + at, n);
		out[n] = 0;
	}
	return out;
}

static void t_links(void)
{
	static const struct { const char *text, *link; } cases[] = {
		{ "See https://atari.org/news.", "https://atari.org/news" },
		{ "(at http://example.com/a_(b))!", "http://example.com/a_(b)" },
		{ "go to www.frogfind.com, then", "www.frogfind.com" },
		{ "<http://example.com/x?a=1&b=2>", "http://example.com/x?a=1&b=2" },
		{ "\"HTTP://EXAMPLE.COM\"", "HTTP://EXAMPLE.COM" },
		{ "write to mailto:dana@example.com?subject=Hi;", "mailto:dana@example.com?subject=Hi" },
		{ "**https://bold.example/**", "https://bold.example/" },
		{ "not xhttp://a.b or a.www.b or http:// or www.", "" },
		{ "\xD6 http://example.com/\xD6", "http://example.com/" },
		{ "\xD7\xD6\xC3-www.atari.org \xD6", "www.atari.org" },
	};
	short k;
	char *u;
	for (k = 0; k < (short)(sizeof(cases) / sizeof(cases[0])); k++)
		CHECK(!strcmp(first_link(cases[k].text), cases[k].link), "link in [%s]: [%s]", cases[k].text,
		      first_link(cases[k].text));
	{
		const char *t = "one http://a.example two www.b.example";
		long at, n, from = 0, found = 0;
		while (link_next(t, (long)strlen(t), from, &at, &n)) {
			found++;
			from = at + n;
		}
		CHECK(found == 2, "two links, got %ld", found);
	}
	u = link_url("www.atari.org", 13);
	CHECK(!strcmp(u, "http://www.atari.org"), "www gets http:// [%s]", u);
	free(u);
	CHECK(link_wanted("https://x") && link_wanted("mailto:a@b") && !link_wanted("javascript:x()") &&
	      !link_wanted("#top") && !link_wanted("http://"), "link_wanted");
	{
		const char *h = "<p>Read <a class=x href=\"https://example.com/a?x=1&amp;y=2\">the <b>news</b></a>"
				" or <A HREF='mailto:dana@example.com'> Dana </A>, not <a href=\"#top\">top</a>"
				" or <a href=\"javascript:go()\">this</a>.</p><pre>a\r\nb</pre><a href=\"http://x.example\">x";
		MLINK *lk = 0;
		short nl = 0;
		long n;
		char *t = html_to_text_links(h, strlen(h), &n, &lk, &nl);
		CHECK(!strcmp(t, "Read the news or Dana , not top or this.\n\na\nbx"), "html links text [%s]", t);
		CHECK(nl == 3, "three links kept, got %d", nl);
		if (nl == 3) {
			CHECK(!strncmp(t + lk[0].at, "the news", lk[0].n) && lk[0].n == 8 &&
			      !strcmp(lk[0].url, "https://example.com/a?x=1&y=2"), "first link [%.*s] %s",
			      (int)lk[0].n, t + lk[0].at, lk[0].url);
			CHECK(!strncmp(t + lk[1].at, "Dana", lk[1].n) && lk[1].n == 4 &&
			      !strcmp(lk[1].url, "mailto:dana@example.com"), "second link [%.*s] %s",
			      (int)lk[1].n, t + lk[1].at, lk[1].url);
			CHECK(lk[2].n == 1 && t[lk[2].at] == 'x', "an unclosed <a> ends with the text");
		}
		for (n = 0; n < nl; n++)
			free(lk[n].url);
		free(lk);
		free(t);
	}
	{
		/* a reply as Gmail sends it: the HTML chosen, its link by its
		   name, the quote as "> " lines, a picture link by its alt */
		const char *raw = "Subject: Re: show\r\nContent-Type: multipart/alternative; boundary=a\r\n\r\n"
				  "--a\r\nContent-Type: text/plain\r\n\r\nSee https://x.example/p\r\n> old\r\n"
				  "--a\r\nContent-Type: text/html\r\n\r\n<div>See the <a href=\"https://x.example/p\">page</a>.</div>"
				  "<blockquote>old <a href=\"http://y.example\">y</a><blockquote>older</blockquote></blockquote>"
				  "<a href=\"https://shop.example/\"><img src=\"b.png\" alt=\"Shop &amp; save\"></a>\r\n--a--\r\n";
		MSG *m = mime_parse(raw, strlen(raw));
		CHECK(m && m->html && !strcmp(m->text, "See the page.\n\n> old y\n\n>> older\n\nShop & save"),
		      "HTML reply: [%s]", m ? m->text : "");
		CHECK(m && m->nlinks == 3, "its links: %d", m ? m->nlinks : -1);
		if (m && m->nlinks == 3) {
			CHECK(!strncmp(m->text + m->links[0].at, "page", 4) && m->links[0].n == 4, "by its name");
			CHECK(!strncmp(m->text + m->links[1].at, "y", 1) && m->links[1].n == 1, "in a quote, past its marks");
			CHECK(!strncmp(m->text + m->links[2].at, "Shop & save", 11) && m->links[2].n == 11 &&
			      !strcmp(m->links[2].url, "https://shop.example/"), "a picture by its alt");
		}
		mime_free(m);
	}
	{
		const char *raw = "Subject: links\r\nContent-Type: multipart/mixed; boundary=b\r\n\r\n"
				  "--b\r\nContent-Type: text/html\r\n\r\n<p>Hi <a href=\"http://one.example\">one</a></p>\r\n"
				  "--b\r\nContent-Type: text/html\r\n\r\n<p>And <a href=\"http://two.example\">two</a></p>\r\n"
				  "--b--\r\n";
		MSG *m = mime_parse(raw, strlen(raw));
		CHECK(m && m->nlinks == 2, "links of two parts: %d", m ? m->nlinks : -1);
		if (m && m->nlinks == 2) {
			CHECK(!strncmp(m->text + m->links[0].at, "one", 3) && !strncmp(m->text + m->links[1].at, "two", 3),
			      "links where their parts' text is [%s]", m->text);
			CHECK(!strcmp(m->links[1].url, "http://two.example"), "second part's link %s", m->links[1].url);
		}
		mime_free(m);
	}
}

static void t_compose(void)
{
	ACCOUNT a;
	char err[200], rc[10][96];
	char *raw, *smtp, text[400];
	long n, sl;
	int k;
	MSG *m;
	memset(&a, 0, sizeof(a));
	strcpy(a.email, "me@example.com");
	strcpy(a.fullname, "Yaary \xC2");
	snprintf(text, sizeof(text),
		 "To: \"Cohen, Dana\" <dana@example.com>, avi@example.org\n"
		 "Cc: \n"
		 "Bcc: secret@example.net\n"
		 "Subject: %s 1990\n"
		 "\n"
		 "%s, this is EMail.\n.leading dot\n", shalom_atari, shalom_atari);
	raw = compose_build(&a, text, strlen(text), "<abc@example.com>", "<abc@example.com>", err, sizeof(err), &n);
	CHECK(raw != 0, "build: %s", err);
	if (!raw)
		return;
	k = compose_rcpts(raw, n, rc, 10);
	CHECK(k == 3 && !strcmp(rc[0], "dana@example.com") && !strcmp(rc[2], "secret@example.net"),
	      "rcpts %d", k);
	smtp = compose_for_smtp(raw, n, &sl);
	CHECK(!strstr(smtp, "secret@"), "bcc stripped");
	CHECK(strstr(smtp, "Content-Transfer-Encoding: quoted-printable") != 0, "qp body");
	m = mime_parse(smtp, sl);
	CHECK(!strcmp(m->subject, "\xD6\xCD\xC7\xDA 1990"), "subject round trip [%s]", m->subject);
	CHECK(strstr(m->text, "\xD6\xCD\xC7\xDA, this is EMail.") != 0, "body round trip [%s]", m->text);
	CHECK(strstr(m->from, "Yaary \xC2") != 0, "from name round trip [%s]", m->from);
	CHECK(strstr(m->to, "Cohen, Dana") != 0, "quoted name [%s]", m->to);
	mime_free(m);
	free(raw);
	free(smtp);

	strcpy(opt.signature, "Yaary\nSent from my Falcon");
	raw = compose_new(&a, "dana@example.com");
	CHECK(!strcmp(raw, "To: dana@example.com\nCc: \nSubject: \n\n\n\n-- \nYaary\nSent from my Falcon"),
	      "new message with signature [%s]", raw);
	free(raw);

	/* a forward whose To line runs past 512 bytes keeps all of it and what
	   follows (common's sb_printf cut longer lines until bfc4656) */
	{
		static char to[700], tail[64];
		MSG fm;
		int k;
		memset(&fm, 0, sizeof(fm));
		for (k = 0; k < 30; k++)
			snprintf(to + strlen(to), sizeof(to) - strlen(to), "%sreader%02d@example.com", k ? ", " : "", k);
		fm.from = "Avi <avi@example.com>";
		fm.date = "Tue, 20 Oct 2026 09:00:00 +0300";
		fm.subject = "Notes";
		fm.to = to;
		fm.text = "The body.";
		raw = compose_forward(&a, &fm, 0);
		snprintf(tail, sizeof(tail), "To: %.20s", to);
		CHECK(strlen(to) > 512 && raw && strstr(raw, to) && strstr(raw, "reader29@example.com\n\nThe body."),
		      "forward: a To line of %d bytes kept whole, the text after it", (int)strlen(to));
		free(raw);
	}

	/* mailto: links, as EContact sends them with VA_START */
	opt.signature[0] = 0;
	raw = compose_mailto(&a, "Maya Carter <maya@pixelpress.example>");
	CHECK(!strcmp(raw, "To: Maya Carter <maya@pixelpress.example>\nCc: \nSubject: \n\n"),
	      "mailto: a name and address [%s]", raw);
	free(raw);
	raw = compose_mailto(&a, "a@b.example,c@d.example?subject=Hello%20there&cc=e@f.example&body=Line%201%0D%0ALine%202");
	CHECK(!strcmp(raw, "To: a@b.example,c@d.example\nCc: e@f.example\nSubject: Hello there\n\nLine 1\nLine 2"),
	      "mailto: subject, cc, body, escapes [%s]", raw);
	free(raw);
	raw = compose_mailto(&a, "?to=x@y.example&TO=z@y.example&Subject=a%0Ab&subject=second&odd&=v&body=%zz%4");
	CHECK(!strcmp(raw, "To: x@y.example, z@y.example\nCc: \nSubject: a b\n\n%zz%4"),
	      "mailto: to= twice, one subject, a line break kept out of it, bad escapes kept [%s]", raw);
	free(raw);
	raw = compose_mailto(&a, "");
	CHECK(!strcmp(raw, "To: \nCc: \nSubject: \n\n"), "mailto: nothing [%s]", raw);
	free(raw);
	strcpy(opt.signature, "Yaary");
	raw = compose_mailto(&a, "q@r.example?body=Hi");
	CHECK(!strcmp(raw, "To: q@r.example\nCc: \nSubject: \n\nHi\n\n-- \nYaary"), "mailto: body, then the signature [%s]", raw);
	free(raw);

	/* a reply and a forward: the signature goes with what is typed, above the quote */
	{
		MSG o;
		memset(&o, 0, sizeof(o));
		o.from = "dana@example.com";
		o.date = "Tue, 20 Oct 2026 10:00:00 +0300";
		o.subject = "Lunch";
		o.to = "me@example.com";
		o.cc = o.reply_to = "";
		o.text = "See you at one.";
		raw = compose_reply(&a, &o, 0);
		CHECK(!strcmp(raw, "To: dana@example.com\nCc: \nSubject: Re: Lunch\n\n\n\nYaary\n\n"
			      "On Tue, 20 Oct 2026 10:00:00 +0300,\ndana@example.com wrote:\n> See you at one.\n"),
		      "reply: the signature above the quote [%s]", raw);
		free(raw);
		raw = compose_forward(&a, &o, 0);
		CHECK(!strcmp(raw, "To: \nCc: \nSubject: Fwd: Lunch\n\n\n\nYaary\n\n---------- Forwarded message ----------\n"
			      "From: dana@example.com\nDate: Tue, 20 Oct 2026 10:00:00 +0300\nSubject: Lunch\nTo: me@example.com\n\n"
			      "See you at one."),
		      "forward: the signature above the forwarded text [%s]", raw);
		free(raw);
		opt.signature[0] = 0;
		raw = compose_reply(&a, &o, 0);
		CHECK(!strncmp(raw, "To: dana@example.com\nCc: \nSubject: Re: Lunch\n\n\n\nOn Tue", 50),
		      "reply without a signature, as before [%s]", raw);
		free(raw);
	}
}

static void t_bidi(void)
{
	char out[64];
	/* "shalom 1990" in a Hebrew paragraph: number stays LTR, word reversed, at the right */
	const char *s = "\xD6\xCD\xC7\xDA 1990";
	bidi_visual(s, (short)strlen(s), bidi_is_rtl(s, (short)strlen(s)), out);
	CHECK(!memcmp(out, "1990 \xDA\xC7\xCD\xD6", 9), "bidi visual [%.9s]", out);
}

/* the root certificates shipped with EMail load as BearSSL trust anchors */
static void t_tls(void)
{
	char err[200];
	int n;
	snprintf(tls_roots_cache, sizeof(tls_roots_cache), "/tmp/mail-unit-roots.%d", (int)getpid());
	remove(tls_roots_cache);
	n = tls_load_anchors("common/certs/CACERT.PEM", err, sizeof(err));
	CHECK(n == 121, "common/certs/CACERT.PEM: %d roots (%s)", n, n ? "" : err);
	CHECK(tls_load_anchors("common/certs/CACERT.PEM", err, sizeof(err)) == n, "anchors loaded once");
	CHECK(pf_size(tls_roots_cache) > 1000, "decoded roots cached");
	tls_free_anchors();
	n = tls_load_anchors("common/certs/CACERT.PEM", err, sizeof(err));
	CHECK(n == 121, "roots read back from the cache: %d", n);
	remove(tls_roots_cache);
}

static void t_num(void)
{
	CHECK(!strcmp(num(0), "0"), "0");
	CHECK(!strcmp(num(999), "999"), "999");
	CHECK(!strcmp(num(1000), "1,000"), "1,000: %s", num(1000));
	CHECK(!strcmp(num(1234567), "1,234,567"), "1,234,567: %s", num(1234567));
	CHECK(!strcmp(num(-45210), "-45,210"), "-45,210: %s", num(-45210));
}

static void forget_accounts(void)
{
	while (naccts)
		free(accts[--naccts]);
}

/* time zones by name, like ECal: summer time by the date, and the
   machine's zone found from a POSIX TZ */
static void t_zone(void)
{
	char dir[64], path[100];
	snprintf(dir, sizeof(dir), "/tmp/mail-unit-tz.%d", (int)getpid());
	mkdir(dir, 0755);
	snprintf(path, sizeof(path), "%s/email.inf", dir);
	pf_save(path, "[OPTIONS]\r\nTIMEZONE=Asia/Jerusalem\r\n", 34);
	forget_accounts();
	store_init(dir);
	CHECK(!strcmp(opt.tzname, "Asia/Jerusalem"), "TIMEZONE read: %s", opt.tzname);
	CHECK(zone_offset_at(1783000000UL) == 180, "Jerusalem in July 2026: +3");	/* 2026-07-02 */
	CHECK(zone_offset_at(1767225600UL) == 120, "Jerusalem in January: +2");	/* 2026-01-01 */
	pf_save(path, "[OPTIONS]\r\n", 11);
	setenv("TZ", "IST-2IDT,M3.4.4/26,M10.5.0", 1);
	forget_accounts();
	store_init(dir);
	CHECK(!strcmp(opt.tzname, "Asia/Jerusalem"), "TZ=IST-2IDT found: %s", opt.tzname);
	setenv("TZ", "Europe/Paris", 1);
	forget_accounts();
	store_init(dir);
	CHECK(!strcmp(opt.tzname, "Europe/Paris"), "TZ=Europe/Paris found: %s", opt.tzname);
	unsetenv("TZ");
	/* the message list's short date (decided 24 Nov 2026), in Jerusalem */
	pf_save(path, "[OPTIONS]\r\nTIMEZONE=Asia/Jerusalem\r\n", 34);
	forget_accounts();
	store_init(dir);
	{
		char d[16];
		unsigned long now = 1783000000UL;	/* 2026-07-02 13:46 UTC, 16:46 there */
		date_short(now - 3600, now, d, sizeof(d));
		CHECK(!strcmp(d, "15:46"), "today: the time, got %s", d);
		date_short(1782939600UL, now, d, sizeof(d));	/* 2026-07-01 21:00 UTC: 2 Jul 00:00 there */
		CHECK(!strcmp(d, "00:00"), "today by the local clock, got %s", d);
		date_short(1782939540UL, now, d, sizeof(d));	/* a minute before: 1 Jul 23:59 there */
		CHECK(!strcmp(d, "01.07"), "yesterday: day and month, got %s", d);
		date_short(1767225600UL, now, d, sizeof(d));	/* 2026-01-01 00:00 UTC */
		CHECK(!strcmp(d, "01.01"), "this year: day and month, got %s", d);
		date_short(1767211200UL, now, d, sizeof(d));	/* 2025-12-31 20:00 UTC: 22:00 there */
		CHECK(!strcmp(d, "31.12.25"), "last year: with the year, got %s", d);
		date_short(0, now, d, sizeof(d));
		CHECK(!d[0], "no date: empty");
		/* where the list's date column needs room for a year: 1 Jan 00:00
		   in Jerusalem is 2025-12-31 22:00 UTC (+2 in winter) */
		CHECK(year_start(now) == 1767218400UL, "year_start: 1 Jan there, got %lu", year_start(now));
		date_short(year_start(now), now, d, sizeof(d));
		CHECK(!strcmp(d, "01.01"), "at the year's start: no year, got %s", d);
		date_short(year_start(now) - 1, now, d, sizeof(d));
		CHECK(!strcmp(d, "31.12.25"), "a second before: the year, got %s", d);
		date_str(now, d, sizeof(d), 1);
		CHECK(!strcmp(d, "02.07.26 16:46"), "date_str as before, got %s", d);
	}
}

/* EMAIL.INF is written only when a setting changed (guidelines 6.1;
   decided 12 Nov 2026): a save with nothing changed leaves the file alone,
   a password included (its seal is kept), one change writes it. A write
   is seen as a new modification time or file */
static struct stat inf_st;
static void inf_mark(const char *path)
{
	stat(path, &inf_st);
}
static int inf_written(const char *path)
{
	struct stat st;
	int w = stat(path, &st) != 0 || st.st_ino != inf_st.st_ino ||
		st.st_mtim.tv_sec != inf_st.st_mtim.tv_sec || st.st_mtim.tv_nsec != inf_st.st_mtim.tv_nsec;
	inf_st = st;
	return w;
}

static void t_inf_unchanged(void)
{
	char dir[64], path[100], *inf;
	long len;
	snprintf(dir, sizeof(dir), "/tmp/mail-unit-inf2.%d", (int)getpid());
	mkdir(dir, 0755);
	snprintf(path, sizeof(path), "%s/email.inf", dir);
	{
		static const char old[] = "[options]\r\ncheck=5\r\n[account]\r\nname=Home\r\n"
			"email=a@me.com\r\nuser=a\r\npass=secret\r\n";
		pf_save(path, old, (long)strlen(old));
	}
	forget_accounts();
	store_init(dir);
	CHECK(store_save_settings() == 0, "the old INF written in the new form");
	forget_accounts();
	store_init(dir);
	CHECK(!strcmp(accts[0]->pass, "secret"), "password read back");
	inf_mark(path);
	usleep(20000);
	CHECK(store_save_settings() == 0 && !inf_written(path), "nothing changed: not written (twice, as at a quit)");
	CHECK(store_save_settings() == 0 && !inf_written(path), "and again not");
	opt.check = 7;
	usleep(20000);
	CHECK(store_save_settings() == 0 && inf_written(path) && (inf = pf_load(path, &len)) != 0 &&
	      strstr(inf, "\r\nCHECK=7\r\n"), "one setting changed: written");
	free(inf);
	CHECK(store_save_settings() == 0 && !inf_written(path), "then not again");
	strcpy(accts[0]->pass, "other");
	usleep(20000);
	CHECK(store_save_settings() == 0 && inf_written(path), "a new password: written");
	CHECK(store_save_settings() == 0 && !inf_written(path), "its new seal kept: not again");
	pf_remove(path);
	CHECK(store_save_settings() == 0 && inf_written(path) && pf_size(path) > 0, "a removed file: written again");
	opt.check = 5;
	pf_remove(path);
	rmdir(dir);
}

/* EMAIL.INF: names in capitals, a note, the setting and an empty line;
   read back the same, a password with " ;" and the two-line signature too */
static void t_inf(void)
{
	char dir[64], path[100], *inf, *p;
	ACCOUNT *a;
	long len;
	int blank_after = 1;
	snprintf(dir, sizeof(dir), "/tmp/mail-unit-inf.%d", (int)getpid());
	mkdir(dir, 0755);
	snprintf(path, sizeof(path), "%s/email.inf", dir);
	{
		static const char old[] = "[options]\r\ntz=180\r\nsignature=Dana\\nTel Aviv\r\n"
			"peoplefile=1\r\npeopledir=C:\\ECONTACT\r\n[account]\r\nname=Home\r\n"
			"email=a@me.com\r\nuser=a\r\npass=x ;y\r\n";
		pf_save(path, old, (long)strlen(old));
	}
	unsetenv("TZ");			/* no machine zone: the old minutes decide */
	CHECK(store_init(dir) == 1, "old lower-case EMAIL.INF read");
	CHECK(opt.tzname[0] && zone_offset_now() == 180, "TZ=180 became a zone: %s", opt.tzname);
	CHECK(!strcmp(accts[0]->pass, "x ;y"), "password with ' ;' kept: %s", accts[0]->pass);
	CHECK(store_save_settings() == 0, "settings saved");
	inf = pf_load(path, &len);
	CHECK(inf && strstr(inf, "\r\n[OPTIONS]\r\n") && strstr(inf, "\r\n[ACCOUNT]\r\n"), "sections in capitals");
	CHECK(inf && strstr(inf, "; your time zone") && strstr(inf, "\r\nTIMEZONE=") && !strstr(inf, "\r\nTZ="),
	      "note, TIMEZONE=, empty line");
	CHECK(inf && strstr(inf, "\r\nPASS={E}") && !strstr(inf, "x ;y"), "PASS written encrypted");
	CHECK(inf && strstr(inf, "\r\nPEOPLEFILE=1\r\n") && strstr(inf, "\r\nPEOPLEDIR=C:\\ECONTACT\r\n"),
	      "PEOPLEFILE=, and PEOPLEDIR= as it is (one backslash)");
	CHECK(inf && strstr(inf, "\r\nSIGNATURE=Dana\\nTel Aviv\r\n") &&
	      strstr(inf, "\r\nSIGNATURE=") < strstr(inf, "\r\n[ACCOUNT]\r\n"), "SIGNATURE written, in [OPTIONS]");
	/* every setting line: a note above, an empty line below */
	for (p = inf; p && (p = strstr(p, "\r\n")); p += 2) {
		const char *l = p + 2;
		if (*l >= 'A' && *l <= 'Z' && strchr(l, '=') && strchr(l, '=') < strstr(l, "\r\n"))
			if (strncmp(strstr(l, "\r\n"), "\r\n\r\n", 4))
				blank_after = 0;
	}
	CHECK(blank_after, "an empty line after every setting");
	forget_accounts();		/* store_init adds to what is loaded */
	store_init(dir);
	a = accts[0];
	CHECK(!strcmp(a->pass, "x ;y") && !strcmp(opt.signature, "Dana\nTel Aviv") && zone_offset_now() == 180,
	      "read back from the new EMAIL.INF");
	CHECK(opt.peoplefile == 1 && !strcmp(opt.peopledir, "C:\\ECONTACT"), "EContact's file read back: %d %s",
	      opt.peoplefile, opt.peopledir);
	CHECK(!store_lost_passwords, "EMAIL.KEY opens them");
	/* the round trip's place (guidelines 4.6): written when kept, read back */
	str_copy(opt.resume_acct, "Home", sizeof(opt.resume_acct));
	str_copy(opt.resume_folder, "INBOX/Lists", sizeof(opt.resume_folder));
	opt.resume_uid = 4123456789UL;
	opt.resume_top = 37;
	opt.resume_line = 12;
	CHECK(store_save_settings() == 0, "saved with the round trip's place");
	free(inf);
	inf = pf_load(path, &len);
	CHECK(inf && strstr(inf, "\r\nRESUMEACCOUNT=Home\r\n\r\nRESUMEFOLDER=INBOX/Lists\r\n\r\n"
			     "RESUMEMESSAGE=4123456789\r\n\r\nRESUMETOP=37\r\n\r\nRESUMELINE=12\r\n\r\n"),
	      "RESUME...= written, each with an empty line after it");
	memset(opt.resume_acct, 0, sizeof(opt.resume_acct));
	opt.resume_uid = 0;
	forget_accounts();
	store_init(dir);
	CHECK(!strcmp(opt.resume_acct, "Home") && !strcmp(opt.resume_folder, "INBOX/Lists") &&
	      opt.resume_uid == 4123456789UL && opt.resume_top == 37 && opt.resume_line == 12,
	      "the place read back: %s %s %lu %ld %ld", opt.resume_acct, opt.resume_folder, opt.resume_uid,
	      opt.resume_top, opt.resume_line);
	opt.resume_acct[0] = 0;
	store_save_settings();
	free(inf);
	inf = pf_load(path, &len);
	CHECK(inf && !strstr(inf, "RESUME"), "no place kept: no RESUME...= lines");
	forget_accounts();
	store_init(dir);
	a = accts[0];
	/* the new-mail bell (decided 27 Nov 2026): on unless set, kept */
	CHECK(opt.bell == 1, "BELL on when not given");
	opt.bell = 0;
	CHECK(store_save_settings() == 0, "saved with BELL=0");
	free(inf);
	inf = pf_load(path, &len);
	CHECK(inf && strstr(inf, "\r\nBELL=0\r\n"), "BELL=0 written");
	forget_accounts();
	store_init(dir);
	CHECK(opt.bell == 0, "BELL=0 read back");
	opt.bell = 1;
	store_save_settings();
	forget_accounts();
	store_init(dir);
	a = accts[0];
	/* "Start offline": off unless set, kept; EMail starts as it says */
	CHECK(opt.startoffline == 0 && opt.offline == 0, "STARTOFFLINE off when not given: online");
	opt.startoffline = 1;
	opt.offline = 0;		/* (the menu's, this session) */
	CHECK(store_save_settings() == 0, "saved with STARTOFFLINE=1");
	forget_accounts();
	store_init(dir);
	CHECK(opt.startoffline == 1 && opt.offline == 1, "STARTOFFLINE=1 read back: starts offline");
	opt.startoffline = 0;
	store_save_settings();
	forget_accounts();
	store_init(dir);
	{
		/* an EMail 1.58 INF that was left offline starts offline */
		char *t = pf_load(path, &len), *o = t ? strstr(t, "\r\nSTARTOFFLINE=0\r\n") : 0;
		SBUF b;
		sb_init(&b);
		if (o) {
			sb_add(&b, t, o - t);
			sb_adds(&b, "\r\nOFFLINE=1\r\n");	/* in its place, as 1.58 wrote it */
			sb_adds(&b, o + strlen("\r\nSTARTOFFLINE=0\r\n"));
		}
		CHECK(o != 0, "STARTOFFLINE=0 written");
		pf_save(path, b.s, b.len);
		forget_accounts();
		store_init(dir);
		CHECK(opt.startoffline == 1 && opt.offline == 1, "OFFLINE=1 of an older EMail: starts offline");
		opt.startoffline = 0;
		store_save_settings();
		forget_accounts();
		store_init(dir);
		CHECK(opt.offline == 0, "and online again once the setting is off");
		free(t);
		sb_free(&b);
	}
	/* in steps (EMAILCHK.ACC): the same, a few lines a step */
	{
		int steps = 0;
		forget_accounts();
		CHECK(store_begin(dir), "store_begin finds EMAIL.INF");
		while (store_step())
			steps++;
		CHECK(steps > 2 && naccts == 1 && store_inf_accounts == 1 && !strcmp(accts[0]->pass, "x ;y") &&
		      !strcmp(opt.signature, "Dana\nTel Aviv") && zone_offset_now() == 180,
		      "read in %d steps as at once", steps + 1);
	}
	/* a provider's servers for a Direct connection, IMAP's or POP3's */
	{
		ACCOUNT g;
		memset(&g, 0, sizeof(g));
		str_copy(g.email, "Dana@Gmail.com", sizeof(g.email));
		CHECK(acct_preset(&g) && !strcmp(g.dhost, "imap.gmail.com") && g.dport == 993 &&
		      !strcmp(g.dsmtphost, "smtp.gmail.com") && g.dsmtpport == 465, "Gmail, IMAP: %s %u", g.dhost, g.dport);
		g.pop = 1;
		acct_preset_kind(&g);
		CHECK(!strcmp(g.dhost, "pop.gmail.com") && g.dport == 995, "Gmail, POP3 chosen: %s %u", g.dhost, g.dport);
		g.pop = 0;
		acct_preset_kind(&g);
		CHECK(!strcmp(g.dhost, "imap.gmail.com") && g.dport == 993, "and IMAP again: %s %u", g.dhost, g.dport);
		str_copy(g.dhost, "mail.example.com", sizeof(g.dhost));
		g.dport = 1993;
		g.pop = 1;
		acct_preset_kind(&g);
		CHECK(!strcmp(g.dhost, "mail.example.com") && g.dport == 1993, "a server of one's own stays");
		memset(&g, 0, sizeof(g));
		str_copy(g.email, "dana@icloud.com", sizeof(g.email));
		g.pop = 1;
		CHECK(!acct_preset(&g) && !g.dhost[0], "iCloud has no POP3: left to fill in");
	}
	/* another key: the password is gone, and EMail says so */
	{
		char kf[120];
		snprintf(kf, sizeof(kf), "%s/email.key", dir);
		unlink(kf);
		forget_accounts();
		store_init(dir);
		CHECK(store_lost_passwords && !accts[0]->pass[0], "a new EMAIL.KEY can't open the old passwords");
		unlink(kf);
	}
	{
		char enc[300], dec[100];
		secret_init("/tmp/mail-unit-key");
		secret_encode("app-pass-1234", enc, sizeof(enc));
		CHECK(!strncmp(enc, "{E}", 3) && secret_decode(enc, dec, sizeof(dec)) && !strcmp(dec, "app-pass-1234"),
		      "encrypt and decrypt: %s", enc);
		secret_encode("app-pass-1234", dec, sizeof(dec));
		CHECK(strcmp(enc, dec), "a new nonce each time");
		CHECK(secret_decode("plain", dec, sizeof(dec)) && !strcmp(dec, "plain"), "plain value read as it is");
		unlink("/tmp/mail-unit-key");
	}
	forget_accounts();
	free(inf);
	unlink(path);
	rmdir(dir);
}

/* a folder's index read back (fold_open), as EMail writes it and as older
   EMails and other line ends left it: the same headers whatever path the
   reader takes (memchr for the lines and tabs, UIDs in order at the end,
   one out of order by the search); written again, the same file */
static void t_index(void)
{
	static const char in[] =
		"MAILIDX 4 77 12 50 3 0\n"
		"5\t1\t100\t1790000000\tAvi <a@x>\tHello\tdana@x\t0\t120\n"
		"7\t0\t2000\t1790000100\tDana\tA longer subject, with spaces\tdana@x\t120\t2000\r\n"
		"6\t8\t30\t1790000050\tTal\tOut of order\tdana@x\n"
		"9\t3\t40\t1790000200\t\t\t\t-1\t0";
	static const char want[] =
		"MAILIDX 4 77 12 50 3 0\n"
		"5\t1\t100\t1790000000\tAvi <a@x>\tHello\tdana@x\t0\t120\n"
		"6\t8\t30\t1790000050\tTal\tOut of order\tdana@x\t-1\t0\n"
		"7\t0\t2000\t1790000100\tDana\tA longer subject, with spaces\tdana@x\t120\t2000\n"
		"9\t3\t40\t1790000200\t\t\t\t-1\t0\n";
	char dir[] = "/tmp/mail-idx-XXXXXX", path[200], *got;
	ACCOUNT a;
	FINFO fi;
	FOLDER *f;
	FILE *fp;
	long n;
	CHECK(mkdtemp(dir) != 0, "a folder for the index");
	memset(&a, 0, sizeof(a));
	memset(&fi, 0, sizeof(fi));
	str_copy(a.dir, dir, sizeof(a.dir));
	str_copy(fi.dir, "inbox", sizeof(fi.dir));
	fi.opened = 1;
	snprintf(path, sizeof(path), "%s/inbox", dir);
	mkdir(path, 0755);
	snprintf(path, sizeof(path), "%s/inbox/index.dat", dir);
	fp = fopen(path, "wb");
	fwrite(in, 1, sizeof(in) - 1, fp);
	fclose(fp);
	f = fold_open(&a, &fi);
	CHECK(f && f->n == 4, "four headers read: %ld", f ? f->n : -1L);
	if (f && f->n == 4) {
		CHECK(f->uidvalidity == 77 && f->uidnext == 12 && f->window == 50 && f->exists == 3, "the MAILIDX line");
		CHECK(f->h[0].uid == 5 && f->h[1].uid == 6 && f->h[2].uid == 7 && f->h[3].uid == 9, "in UID order");
		CHECK(f->h[1].flags == 8 && f->h[1].size == 30 && !strcmp(f->h[1].subject, "Out of order") &&
		      f->h[1].off == -1, "the out-of-order line, 7 fields");
		CHECK(!strcmp(f->h[2].to, "dana@x") && f->h[2].plen == 2000, "the CR LF line: %s %ld", f->h[2].to,
		      f->h[2].plen);
		CHECK(f->h[3].date == 1790000200UL && !f->h[3].from[0] && f->h[3].off == -1,
		      "the last line, empty fields, no line end");
		f->dirty = 1;
		CHECK(fold_save(f) == 0, "written again");
		got = pf_load(path, &n);
		CHECK(got && n == (long)sizeof(want) - 1 && !memcmp(got, want, n), "the same index: [%s]", got ? got : "");
		free(got);
		fold_close(f);
	}
	unlink(path);
	snprintf(path, sizeof(path), "%s/inbox", dir);
	rmdir(path);
	rmdir(dir);
}

/* an attachment left on the server, decoded as it comes (decided 21 Nov
   2026): base64 and quoted-printable cut into pieces anywhere, a quantum
   or an "=4" across two of them, decode as the whole does (base64: the
   bytes sent; quoted-printable, a text encoding, as qp_decode reads it) */
static void t_dec_pieces(void)
{
	static char data[20000], out[24000], buf[MIME_DEC_PIECE + 8];
	static MIMEDEC d;
	char *enc, *want;
	long n, i, o, k, step, wl;
	int e, ok;
	for (i = 0; i < (long)sizeof(data); i++)
		data[i] = (char)((i * 7 + i / 13) & 0xff);
	for (e = 0; e < 2; e++) {
		enc = e ? qp_encode(data, sizeof(data), &n) : base64_encode(data, sizeof(data), 76, &n);
		want = e ? qp_decode(enc, n, 0, &wl) : data;
		if (!e)
			wl = sizeof(data);
		ok = 1;
		for (step = 1; step < 4000 && ok; step = step * 3 + 1) {
			mime_dec_init(&d, e ? "quoted-printable" : "base64");
			for (i = o = 0; i < n; i += k) {
				long got;
				k = n - i < step ? n - i : step;
				if (k > MIME_DEC_PIECE)
					k = MIME_DEC_PIECE;
				got = mime_dec_feed(&d, enc + i, k, buf);
				if (o + got <= (long)sizeof(out))
					memcpy(out + o, buf, got);
				o += got;
			}
			ok = o == wl && !memcmp(out, want, wl);
		}
		CHECK(ok, e ? "quoted-printable decoded a piece at a time, cut anywhere, as whole"
			    : "base64 decoded a piece at a time, cut anywhere: the bytes sent");
		if (e)
			free(want);
		free(enc);
	}
}

int main(void)
{
	t_num();
	t_zone();
	t_inf();
	t_inf_unchanged();
	t_dec_pieces();
	t_index();
	t_charset();
	t_mime();
	t_links();
	t_compose();
	t_bidi();
	t_tls();
	printf("%d checks, %d failed\n", checks, fails);
	return fails != 0;
}
