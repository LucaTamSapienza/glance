#ifndef GLANCE_HTML_IMAGES_H
#define GLANCE_HTML_IMAGES_H

/* html_images.h — put the images of an exported page inside the page.
 *
 * Replace the src of every <img> in `html`, those written as raw HTML included,
 * with a data: URI holding the file, so the page can be sent on its own. Relative
 * paths start at `basedir` (NULL: the working directory). Only a file whose content
 * is an image is embedded: a note must not smuggle another file into a page someone
 * shares. An image that is remote, missing or not an image keeps its URL, and one
 * line on stderr says so.
 *
 * Takes ownership of `html`; returns the new page (caller frees), or NULL on OOM. */
char *html_embed_images(char *html, const char *basedir);

#endif /* GLANCE_HTML_IMAGES_H */
