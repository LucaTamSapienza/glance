#ifndef GLANCE_UTIL_H
#define GLANCE_UTIL_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

/* Shared low-level helpers: UTF-8 inspection and whole-file reads. These live
 * in one place so the renderer, editor, and TUI agree on how bytes map to
 * display columns and codepoints. Two widths exist side by side: u8_width()
 * approximates one column per codepoint, and wrapping, search hits and the
 * Reader and editor cursors all count with it, so they agree with one another;
 * u8_display_width() counts what a terminal draws: it sizes table columns, and
 * the Reader lays runs out with it (tui.c: line_screen_col maps between the
 * two). Moving one of the u8_width() callers
 * alone breaks that agreement (ed_byte_to_col and ed_col_to_byte are a pair). */

/* True if b is a UTF-8 continuation byte (0b10xxxxxx). */
int u8_cont(unsigned char b);

/* Number of bytes in the UTF-8 sequence introduced by lead byte b (1..4). */
int u8_runelen(unsigned char b);

/* Approximate width, in columns, of the n-byte UTF-8 span s: its codepoint count. */
int u8_width(const char *s, size_t n);

/* Terminal columns of the n-byte UTF-8 span s, by the usual wcwidth() rules:
 * East Asian Wide and Fullwidth codepoints (CJK, most emoji) take two, marks
 * and format characters zero, the rest one (tables in width_table.h); an emoji
 * sequence (✔️, 👍🏽, 👨‍👩‍👧) counts as the one two-column glyph it draws. */
int u8_display_width(const char *s, size_t n);

/* Bytes of the longest start of s that takes at most `cols` terminal columns, never
 * cutting a glyph; its width goes to *width when that is not NULL. */
size_t u8_fit(const char *s, size_t n, int cols, int *width);

/* Decode a character reference (`&amp;`, `&#8212;`) of n bytes into out as UTF-8;
 * returns the bytes written, or 0 for a name glance does not know. */
size_t u8_entity(const char *s, size_t n, char out[4]);

/* A copy of s safe to draw: a control character becomes a visible picture (ESC is ␛),
 * a NUL or a byte that is not UTF-8 becomes U+FFFD, and a byte order mark at the start
 * is dropped. Newlines, carriage returns and tabs stay. Returns a malloc'd,
 * NUL-terminated string (length in *out_len), or NULL on allocation failure. */
char *u8_clean(const char *s, size_t n, size_t *out_len);

/* Encode codepoint cp as UTF-8 into out (>= 4 bytes); returns bytes written. */
int u8_encode(uint32_t cp, char *out);

/* Read all of stream f into a malloc'd, NUL-terminated buffer; *len gets the
 * byte length. Returns NULL when it cannot be read to its end (errno says why) or on
 * allocation failure. */
char *read_file(FILE *f, size_t *len);

/* Milliseconds on a clock that only goes forward. */
long long now_ms(void);

/* The part of a path after its last slash. */
const char *path_base(const char *path);

/* Resolve `src` against directory `basedir`: an absolute path is copied as-is,
 * a relative one is joined onto basedir (or the cwd when basedir is NULL), and a
 * URL (http/https) yields NULL. Returns a malloc'd path the caller frees, or
 * NULL for a URL / allocation failure. */
char *path_resolve(const char *basedir, const char *src);

#endif /* GLANCE_UTIL_H */
