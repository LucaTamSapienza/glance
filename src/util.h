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

/* Encode codepoint cp as UTF-8 into out (>= 4 bytes); returns bytes written. */
int u8_encode(uint32_t cp, char *out);

/* Read all of stream f into a malloc'd, NUL-terminated buffer; *len gets the
 * byte length. Returns NULL on allocation failure. */
char *read_file(FILE *f, size_t *len);

/* Resolve `src` against directory `basedir`: an absolute path is copied as-is,
 * a relative one is joined onto basedir (or the cwd when basedir is NULL), and a
 * URL (http/https) yields NULL. Returns a malloc'd path the caller frees, or
 * NULL for a URL / allocation failure. */
char *path_resolve(const char *basedir, const char *src);

#endif /* GLANCE_UTIL_H */
