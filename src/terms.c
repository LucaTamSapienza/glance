/* terms.c — the words by which a question finds a note (see terms.h). */
#include "terms.h"
#include "util.h"

#include <stdint.h>
#include <string.h>

/* The plain letters of U+00C0..U+017F, in order, '*' for a character that is no letter and
 * two characters for each: "ae" for the ligature, a space when one is enough. */
static const char LATIN[] =
    "a a a a a a aec e e e e i i i i d n o o o o o * o u u u u y thss"
    "a a a a a a aec e e e e i i i i d n o o o o o * o u u u u y thy "
    "a a a a a a c c c c c c c c d d d d e e e e e e e e e e g g g g g g g g "
    "h h h h i i i i i i i i i i ijijj j k k k l l l l l l l l l l n n n n n n n n n "
    "o o o o o o oeoer r r r r r s s s s s s s s t t t t t t "
    "u u u u u u u u u u u u w w y y y z z z z z z s ";

/* Decode the character at s[*i], moving *i past it; a byte that is not UTF-8 counts as a space. */
static uint32_t decode(const char *s, size_t n, size_t *i) {
    unsigned char c = (unsigned char)s[*i];
    int len = u8_runelen(c);
    uint32_t cp = len == 1 ? c : c & (0x7Fu >> len);
    if (c >= 0x80 && (len == 1 || *i + (size_t)len > n)) { ++*i; return ' '; }
    for (int k = 1; k < len; k++) {
        if (!u8_cont((unsigned char)s[*i + (size_t)k])) { ++*i; return ' '; }
        cp = cp << 6 | ((unsigned char)s[*i + (size_t)k] & 0x3F);
    }
    *i += (size_t)len;
    return cp;
}

/* Is it a character of a script written without spaces between words? */
static int stands_alone(uint32_t cp) {
    return (cp >= 0x0E00 && cp < 0x0E80) || (cp >= 0x3040 && cp < 0x3100) || (cp >= 0x3400 && cp < 0xA000) ||
           (cp >= 0xF900 && cp < 0xFB00) || (cp >= 0x20000 && cp < 0x32000);
}

/* Write the lowercase, accentless form of cp into out (up to 4 bytes). Returns its length,
 * 0 for a mark that belongs to the letter before it, or -1 when cp ends a word. */
static int fold(uint32_t cp, char out[4]) {
    if (cp >= 'A' && cp <= 'Z') cp += 32;
    if ((cp >= 'a' && cp <= 'z') || (cp >= '0' && cp <= '9')) { out[0] = (char)cp; return 1; }
    if (cp >= 0xC0 && cp < 0x180) {
        const char *l = LATIN + (cp - 0xC0) * 2;
        if (*l == '*') return -1;
        memcpy(out, l, 2);
        return l[1] == ' ' ? 1 : 2;
    }
    if (cp >= 0x300 && cp < 0x370) return 0;
    if (cp < 0x180 || (cp >= 0x2000 && cp < 0x2C00) || (cp >= 0x3000 && cp < 0x3040) || (cp >= 0xE000 && cp < 0xF900) ||
        (cp >= 0xFE00 && cp < 0xFE70) || (cp >= 0xFF00 && cp < 0xFF10) || (cp >= 0x1F000 && cp < 0x20000)) return -1;
    if ((cp >= 0x391 && cp <= 0x3A9) || (cp >= 0x410 && cp <= 0x42F)) cp += 32;      /* Greek, Cyrillic */
    else if (cp >= 0x400 && cp <= 0x40F) cp += 80;
    return u8_encode(cp, out);
}

/* The next term; see terms.h. */
int term_next(const char *s, size_t n, size_t *at, char out[TERM_MAX]) {
    size_t len = 0;
    int digits = 0;
    while (*at < n) {
        char c[4];
        size_t next = *at;
        uint32_t cp = decode(s, n, &next);
        int k = fold(cp, c);
        if (stands_alone(cp) && len) break;                  /* it is the next one */
        *at = next;
        if (k < 0 && len) break;
        if (k <= 0) continue;
        if (len + (size_t)k < TERM_MAX) { memcpy(out + len, c, (size_t)k); len += (size_t)k; }
        digits |= cp >= '0' && cp <= '9';
        if (stands_alone(cp)) break;
    }
    if (len > 3 && !digits && out[len - 1] == 's' && out[len - 2] != 's') len--;
    if (len > 3 && !digits && strchr("aeio", out[len - 1])) len--;
    out[len] = '\0';
    return len > 0;
}

/* Write the next character of s from *at on, folded, into out, or as it is when it belongs
 * to no word. Returns its length, 0 at the end. */
static int next_folded(const char *s, size_t n, size_t *at, char out[4]) {
    int k = 0;
    while (*at < n && k == 0) {
        uint32_t cp = decode(s, n, at);
        if ((k = fold(cp, out)) < 0) k = u8_encode(cp, out);
    }
    return k;
}

/* Compare two texts loosely; see terms.h. */
int text_same(const char *a, size_t an, const char *b, size_t bn) {
    char x[4], y[4];
    for (size_t i = 0, j = 0; ; ) {
        int k = next_folded(a, an, &i, x), m = next_folded(b, bn, &j, y);
        if (k != m || memcmp(x, y, (size_t)k)) return 0;
        if (!k) return 1;
    }
}

/* The words that hold a sentence together, as term_next writes them. */
static const char FILLER[] = " "
    /* Italian: anche, dove, perché, quanto... */
    "a ad adess agl ai al all anch ancor aver avet avev c che chi ci cio com con cos cui d da dagl dai "
    "dal dall de degl dei del dell dev devon di dop dov dovev e ed era eran ero esser fa fann far fatt "
    "gia gli ha hai hann ho i il in io l la le lei li lo lor lui ma me mi mia mie mio n ne negl nei nel "
    "nell no noi non nostr o ogn oppur or ora per perch piu po poi poss prim puo qua qual qualch quand "
    "quant quell quest qui s se sei senz si sia siam sian son sta stat su sua sue sugl sui sul sull suo t "
    "ti tra tu tua tuo tutt un una uno v va vi voi "
    /* English: about, these, where... */
    "about after all als am an and any are as at be been befor being but by can could did do doe doing "
    "for from had has hav he her his how i if int is it its just may me might mor most must my no nor not "
    "of on onc or our out over shall she should so som such than that the their them then ther thes they "
    "thi thos through to too up us was we wer what when wher which whil who whom whos why will with would "
    "you your ";

/* Whether `term` is one of them; see terms.h. */
int term_is_filler(const char *term) {
    char word[TERM_MAX + 2] = " ";
    strcat(strcat(word, term), " ");
    return strstr(FILLER, word) != NULL;
}

/* Whether any term of `question` is not; see terms.h. */
int terms_telling(const char *question) {
    char term[TERM_MAX];
    for (size_t at = 0; term_next(question, strlen(question), &at, term); )
        if (!term_is_filler(term)) return 1;
    return 0;
}
